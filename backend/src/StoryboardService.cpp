#include "StoryboardService.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "Logger.h"
#include "utils/HttpClient.h"
#include "utils/JsonUtils.h"

namespace {

constexpr std::string_view kScenePlaceholder = "{{SCENE_TEXT}}";

std::string trim(std::string_view text) {
  const auto begin =
      std::find_if_not(text.begin(), text.end(), [](unsigned char c) { return std::isspace(c); });
  const auto end =
      std::find_if_not(text.rbegin(), text.rend(), [](unsigned char c) { return std::isspace(c); }).base();
  if (begin >= end) {
    return std::string();
  }
  return std::string(begin, end);
}

// Use common json_escape from utils
using utils::json_escape;

std::string buildSceneSection(const StoryboardService::Request& request) {
  std::ostringstream out;
  if (!request.sceneTitle.empty()) {
    out << "Заголовок: " << request.sceneTitle << "\n\n";
  }
  if (!request.characters.empty()) {
    out << "Персонажи:" << "\n";
    for (const auto& character : request.characters) {
      out << "- " << character << "\n";
    }
    out << "\n";
  }
  if (!request.locations.empty()) {
    out << "Локации:" << "\n";
    for (const auto& location : request.locations) {
      out << "- " << location << "\n";
    }
    out << "\n";
  }
  if (!request.props.empty()) {
    out << "Реквизит:" << "\n";
    for (const auto& prop : request.props) {
      out << "- " << prop << "\n";
    }
    out << "\n";
  }
  if (!request.keyMoments.empty()) {
    out << "Ключевые моменты:" << "\n";
    for (const auto& moment : request.keyMoments) {
      out << "- " << moment << "\n";
    }
    out << "\n";
  }
  if (!request.visualTone.empty()) {
    out << "Визуальный тон:" << "\n";
    for (const auto& tone : request.visualTone) {
      out << "- " << tone << "\n";
    }
    out << "\n";
  }
  if (!request.tone.empty()) {
    out << "Эмоциональный тон: " << request.tone << "\n\n";
  }
  if (!request.visualStyle.empty()) {
    out << "Визуальный стиль: " << request.visualStyle << "\n\n";
  }
  if (!request.timeOfDay.empty()) {
    out << "Время суток: " << request.timeOfDay << "\n\n";
  }
  out << request.sceneText;
  return out.str();
}

void appendCodepoint(std::string& out, unsigned int codepoint) {
  if (codepoint <= 0x7F) {
    out.push_back(static_cast<char>(codepoint));
  } else if (codepoint <= 0x7FF) {
    out.push_back(static_cast<char>(0xC0 | ((codepoint >> 6) & 0x1F)));
    out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
  } else if (codepoint <= 0xFFFF) {
    out.push_back(static_cast<char>(0xE0 | ((codepoint >> 12) & 0x0F)));
    out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | ((codepoint >> 18) & 0x07)));
    out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
  }
}

struct JsonValue {
  enum class Type { Null, Bool, Number, String, Array, Object };

  Type                             type    = Type::Null;
  double                           number  = 0.0;
  bool                             boolean = false;
  std::string                      string;
  std::vector<JsonValue>           array;
  std::map<std::string, JsonValue> object;

  bool isNull() const {
    return type == Type::Null;
  }
  bool isBool() const {
    return type == Type::Bool;
  }
  bool isNumber() const {
    return type == Type::Number;
  }
  bool isString() const {
    return type == Type::String;
  }
  bool isArray() const {
    return type == Type::Array;
  }
  bool isObject() const {
    return type == Type::Object;
  }

  const JsonValue& requireObjectMember(const std::string& key) const {
    if (!isObject()) {
      throw std::runtime_error("JSON value is not an object");
    }
    auto it = object.find(key);
    if (it == object.end()) {
      throw std::runtime_error("JSON object is missing required key: " + key);
    }
    return it->second;
  }

  const JsonValue& requireArrayIndex(size_t idx) const {
    if (!isArray()) {
      throw std::runtime_error("JSON value is not an array");
    }
    if (idx >= array.size()) {
      throw std::runtime_error("JSON array index out of range");
    }
    return array[idx];
  }

  std::string_view requireStringView() const {
    if (!isString()) {
      throw std::runtime_error("JSON value is not a string");
    }
    return string;
  }
};

class JsonParser {
 public:
  explicit JsonParser(std::string_view input) : input_(input) {}

  JsonValue parse() {
    skipWhitespace();
    JsonValue value = parseValue();
    skipWhitespace();
    if (!eof()) {
      throw std::runtime_error("Unexpected trailing characters in JSON");
    }
    return value;
  }

 private:
  std::string_view input_;
  size_t           pos_ = 0;

  bool eof() const {
    return pos_ >= input_.size();
  }

  char peek() const {
    if (eof()) {
      throw std::runtime_error("Unexpected end of JSON input");
    }
    return input_[pos_];
  }

  char get() {
    char c = peek();
    ++pos_;
    return c;
  }

  void expect(char expected) {
    char c = get();
    if (c != expected) {
      std::ostringstream msg;
      msg << "Expected '" << expected << "' but found '" << c << "'";
      throw std::runtime_error(msg.str());
    }
  }

  void skipWhitespace() {
    while (!eof() && std::isspace(static_cast<unsigned char>(input_[pos_]))) {
      ++pos_;
    }
  }

  JsonValue parseValue() {
    char c = peek();
    switch (c) {
      case 'n':
        return parseLiteral("null", JsonValue{});
      case 't':
        return parseLiteral("true", JsonValue{.type = JsonValue::Type::Bool, .boolean = true});
      case 'f':
        return parseLiteral("false", JsonValue{.type = JsonValue::Type::Bool, .boolean = false});
      case '"':
        return parseString();
      case '{':
        return parseObject();
      case '[':
        return parseArray();
      default:
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
          return parseNumber();
        }
        throw std::runtime_error("Invalid character in JSON value");
    }
  }

  JsonValue parseLiteral(std::string_view literal, JsonValue value) {
    for (char expected : literal) {
      if (get() != expected) {
        throw std::runtime_error("Invalid literal in JSON");
      }
    }
    return value;
  }

  JsonValue parseNumber() {
    size_t start = pos_;
    if (input_[pos_] == '-') {
      ++pos_;
    }
    if (pos_ >= input_.size()) {
      throw std::runtime_error("Invalid number in JSON");
    }
    if (input_[pos_] == '0') {
      ++pos_;
    } else {
      if (!std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        throw std::runtime_error("Invalid number in JSON");
      }
      while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
      }
    }
    if (pos_ < input_.size() && input_[pos_] == '.') {
      ++pos_;
      if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        throw std::runtime_error("Invalid number in JSON");
      }
      while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
      }
    }
    if (pos_ < input_.size() && (input_[pos_] == 'e' || input_[pos_] == 'E')) {
      ++pos_;
      if (pos_ < input_.size() && (input_[pos_] == '+' || input_[pos_] == '-')) {
        ++pos_;
      }
      if (pos_ >= input_.size() || !std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        throw std::runtime_error("Invalid number in JSON");
      }
      while (pos_ < input_.size() && std::isdigit(static_cast<unsigned char>(input_[pos_]))) {
        ++pos_;
      }
    }
    const auto numberText = input_.substr(start, pos_ - start);
    JsonValue  result;
    result.type   = JsonValue::Type::Number;
    result.number = std::strtod(std::string(numberText).c_str(), nullptr);
    return result;
  }

  JsonValue parseString() {
    expect('"');
    std::string out;
    while (true) {
      if (eof()) {
        throw std::runtime_error("Unterminated string in JSON");
      }
      char c = get();
      if (c == '"') {
        break;
      }
      if (c == '\\') {
        if (eof()) {
          throw std::runtime_error("Unterminated escape sequence in JSON");
        }
        char esc = get();
        switch (esc) {
          case '"':
            out.push_back('"');
            break;
          case '\\':
            out.push_back('\\');
            break;
          case '/':
            out.push_back('/');
            break;
          case 'b':
            out.push_back('\b');
            break;
          case 'f':
            out.push_back('\f');
            break;
          case 'n':
            out.push_back('\n');
            break;
          case 'r':
            out.push_back('\r');
            break;
          case 't':
            out.push_back('\t');
            break;
          case 'u': {
            unsigned int codepoint = 0;
            for (int i = 0; i < 4; ++i) {
              if (eof()) {
                throw std::runtime_error("Invalid unicode escape in JSON");
              }
              char h = get();
              codepoint <<= 4;
              if (h >= '0' && h <= '9') {
                codepoint |= static_cast<unsigned int>(h - '0');
              } else if (h >= 'a' && h <= 'f') {
                codepoint |= static_cast<unsigned int>(h - 'a' + 10);
              } else if (h >= 'A' && h <= 'F') {
                codepoint |= static_cast<unsigned int>(h - 'A' + 10);
              } else {
                throw std::runtime_error("Invalid hex digit in unicode escape");
              }
            }
            appendCodepoint(out, codepoint);
            break;
          }
          default:
            throw std::runtime_error("Invalid escape sequence in JSON");
        }
      } else {
        out.push_back(c);
      }
    }
    JsonValue result;
    result.type   = JsonValue::Type::String;
    result.string = std::move(out);
    return result;
  }

  JsonValue parseArray() {
    expect('[');
    JsonValue result;
    result.type = JsonValue::Type::Array;
    skipWhitespace();
    if (!eof() && input_[pos_] == ']') {
      ++pos_;
      return result;
    }
    while (true) {
      skipWhitespace();
      result.array.push_back(parseValue());
      skipWhitespace();
      if (eof()) {
        throw std::runtime_error("Unterminated array in JSON");
      }
      char c = get();
      if (c == ']') {
        break;
      }
      if (c != ',') {
        throw std::runtime_error("Expected ',' or ']' in JSON array");
      }
    }
    return result;
  }

  JsonValue parseObject() {
    expect('{');
    JsonValue result;
    result.type = JsonValue::Type::Object;
    skipWhitespace();
    if (!eof() && input_[pos_] == '}') {
      ++pos_;
      return result;
    }
    while (true) {
      skipWhitespace();
      if (eof() || input_[pos_] != '"') {
        throw std::runtime_error("Expected string key in JSON object");
      }
      JsonValue key = parseString();
      skipWhitespace();
      expect(':');
      skipWhitespace();
      JsonValue value = parseValue();
      result.object.emplace(std::move(key.string), std::move(value));
      skipWhitespace();
      if (eof()) {
        throw std::runtime_error("Unterminated object in JSON");
      }
      char c = get();
      if (c == '}') {
        break;
      }
      if (c != ',') {
        throw std::runtime_error("Expected ',' or '}' in JSON object");
      }
    }
    return result;
  }
};

std::string dumpJson(const JsonValue& value) {
  switch (value.type) {
    case JsonValue::Type::Null:
      return "null";
    case JsonValue::Type::Bool:
      return value.boolean ? "true" : "false";
    case JsonValue::Type::Number: {
      std::ostringstream out;
      out << std::setprecision(15) << value.number;
      return out.str();
    }
    case JsonValue::Type::String:
      return std::string("\"") + json_escape(value.string) + "\"";
    case JsonValue::Type::Array: {
      std::string out = "[";
      for (size_t i = 0; i < value.array.size(); ++i) {
        if (i > 0) {
          out.push_back(',');
        }
        out += dumpJson(value.array[i]);
      }
      out.push_back(']');
      return out;
    }
    case JsonValue::Type::Object: {
      std::string out   = "{";
      bool        first = true;
      for (const auto& [key, val] : value.object) {
        if (!first) {
          out.push_back(',');
        }
        first = false;
        out += std::string("\"") + json_escape(key) + "\":" + dumpJson(val);
      }
      out.push_back('}');
      return out;
    }
  }
  return "null";
}

const JsonValue& requireStringField(const JsonValue& object, const char* key) {
  const auto& value = object.requireObjectMember(key);
  if (!value.isString()) {
    throw std::runtime_error(std::string("JSON field '") + key + "' must be a string");
  }
  return value;
}

void validateSceneRef(const JsonValue& sceneRef) {
  if (!sceneRef.isObject()) {
    throw std::runtime_error("scene_ref must be an object");
  }
  LOG_INFO("StoryboardService::validateSceneRef: scene_ref keys: ");
  for (const auto& [key, value] : sceneRef.object) {
    LOG_INFO("StoryboardService::validateSceneRef:   - " << key);
  }
  requireStringField(sceneRef, "prompt");
  // id and image_id are optional - id can be auto-generated if missing
}

void validateCharacters(const JsonValue& characters) {
  if (!characters.isArray()) {
    throw std::runtime_error("characters must be an array");
  }
  for (std::size_t i = 0; i < characters.array.size(); ++i) {
    const auto& entry = characters.array[i];
    if (!entry.isObject()) {
      throw std::runtime_error("characters[" + std::to_string(i) + "] must be an object");
    }
    requireStringField(entry, "id");
    requireStringField(entry, "name");
    requireStringField(entry, "prompt");
    // image_id is optional
  }
}

void validateShotSteps(const JsonValue& steps, const std::string& shotId) {
  if (steps.isNull()) {
    return;  // null steps is allowed
  }
  if (!steps.isArray()) {
    throw std::runtime_error("steps for shot '" + shotId + "' must be an array or null");
  }
  if (steps.array.empty()) {
    return;  // Empty steps array is allowed
  }
  for (std::size_t i = 0; i < steps.array.size(); ++i) {
    const auto& step = steps.array[i];
    if (!step.isObject()) {
      throw std::runtime_error("steps[" + std::to_string(i) + "] for shot '" + shotId +
                               "' must be an object");
    }
    requireStringField(step, "prompt");
    // main_image_id, result_image_id, aux_image_id are optional
  }
}

void validateShots(const JsonValue& shots) {
  if (!shots.isArray() || shots.array.empty()) {
    throw std::runtime_error("shots array must contain at least one shot");
  }
  for (std::size_t i = 0; i < shots.array.size(); ++i) {
    const auto& shot = shots.array[i];
    if (!shot.isObject()) {
      throw std::runtime_error("shots[" + std::to_string(i) + "] must be an object");
    }
    const auto& shotIdValue = requireStringField(shot, "shot_id");
    requireStringField(shot, "description");
    requireStringField(shot, "camera");
    requireStringField(shot, "action");
    // final_image_id is optional
    // steps is optional - if present, validate it
    auto it = shot.object.find("steps");
    if (it != shot.object.end()) {
      validateShotSteps(it->second, shotIdValue.string);
    }
  }
}

void validateStructuredPlan(const JsonValue& payload) {
  if (!payload.isObject()) {
    throw std::runtime_error("LLM structured_output must be an object");
  }
  LOG_INFO("StoryboardService::validateStructuredPlan: validating scene_ref");
  validateSceneRef(payload.requireObjectMember("scene_ref"));
  LOG_INFO("StoryboardService::validateStructuredPlan: validating characters");
  validateCharacters(payload.requireObjectMember("characters"));
  LOG_INFO("StoryboardService::validateStructuredPlan: validating shots");
  validateShots(payload.requireObjectMember("shots"));
}

std::string joinBaseAndPath(std::string base, std::string path) {
  if (base.empty()) {
    return path;
  }
  if (path.empty()) {
    return base;
  }
  if (base.back() == '/' && path.front() == '/') {
    base.pop_back();
  } else if (base.back() != '/' && path.front() != '/') {
    base.push_back('/');
  }
  return base + path;
}

std::string buildUserPrompt(const StoryboardService::Config& cfg, const StoryboardService::Request& request) {
  if (cfg.promptTemplate.empty()) {
    throw std::runtime_error("storyboard prompt template is empty");
  }
  std::string       prompt(cfg.promptTemplate);
  const std::string sceneSection = buildSceneSection(request);
  auto              pos          = prompt.find(kScenePlaceholder);
  if (pos != std::string::npos) {
    prompt.replace(pos, kScenePlaceholder.size(), sceneSection);
  } else {
    prompt.append("\n\n");
    prompt.append(sceneSection);
  }
  if (request.desiredShots > 0) {
    prompt.append("\n\nЕсли позволяет драматургия, постарайся уложиться примерно в ");
    prompt.append(std::to_string(request.desiredShots));
    prompt.append(" шота(ов).");
  }
  return prompt;
}

std::string buildResponseFormat(const StoryboardService::Config& cfg) {
  if (cfg.structuredOutputSchema.empty()) {
    throw std::runtime_error("storyboard structured_output schema is empty");
  }
  std::string out = "\"response_format\":";
  out.append(cfg.structuredOutputSchema);
  return out;
}

std::string buildRequestBody(const StoryboardService::Config& cfg, const std::string& prompt) {
  std::ostringstream body;
  body << "{";
  body << "\"model\":\"" << json_escape(cfg.model) << "\",";
  body << "\"temperature\":" << cfg.temperature << ",";
  const int maxTokens = cfg.maxTokens > 0 ? cfg.maxTokens : 2048;
  body << "\"max_tokens\":" << maxTokens << ",";
  body << "\"messages\":[";
  if (cfg.systemPrompt.empty()) {
    throw std::runtime_error("storyboard system prompt is empty");
  }
  body << "{\"role\":\"system\",\"content\":\"" << json_escape(cfg.systemPrompt) << "\"},";
  body << "{\"role\":\"user\",\"content\":\"" << json_escape(prompt) << "\"}";
  body << "],";
  body << buildResponseFormat(cfg);
  body << "}";
  return body.str();
}

std::string summarizeBodyForError(const std::string& body) {
  constexpr size_t kMax = 256;
  if (body.size() <= kMax) {
    return body;
  }
  return body.substr(0, kMax) + "...";
}

size_t curlWrite(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* buffer = static_cast<std::string*>(userdata);
  buffer->append(ptr, size * nmemb);
  return size * nmemb;
}

JsonValue parseJson(const std::string& text) {
  JsonParser parser(text);
  return parser.parse();
}

}  // namespace

StoryboardService::StoryboardService(Config cfg)
    : cfg_(std::move(cfg)),
      httpClient_(utils::HttpClient::Config{cfg_.baseUrl, cfg_.timeoutSeconds > 0 ? cfg_.timeoutSeconds : 60L,
                                            "wink-storyboard-service/1.0", cfg_.apiKey}) {
  // HttpClient handles curl initialization
}

StoryboardService::Result StoryboardService::Generate(const Request& request) const {
  if (request.sceneText.empty()) {
    throw std::runtime_error("sceneText must not be empty");
  }

  const auto prompt = buildUserPrompt(cfg_, request);
  const auto body   = buildRequestBody(cfg_, prompt);

  LOG_INFO("StoryboardService::Generate: sending request to " << cfg_.baseUrl << cfg_.completionsPath
                                                              << " body_size=" << body.size());

  // Use HttpClient instead of direct curl calls
  utils::HttpClient::Request httpReq;
  httpReq.method      = "POST";
  httpReq.path        = cfg_.completionsPath;
  httpReq.body        = body;
  httpReq.contentType = "application/json";

  auto httpResponse = httpClient_.Execute(httpReq);

  LOG_INFO("StoryboardService::Generate: LLM response httpCode="
           << httpResponse.statusCode << " response_size=" << httpResponse.body.size());
  LOG_INFO("StoryboardService::Generate: LLM raw response (FULL): " << httpResponse.body);
  LOG_INFO("StoryboardService::Generate: LLM raw response (first 2000 chars): " << httpResponse.body.substr(
               0, std::min<size_t>(2000, httpResponse.body.size())));

  if (!httpResponse.success) {
    LOG_ERROR("StoryboardService::Generate: HTTP error "
              << httpResponse.statusCode << " response_preview=" << summarizeBodyForError(httpResponse.body));
    std::ostringstream msg;
    msg << "LLM request returned HTTP " << httpResponse.statusCode;
    if (!httpResponse.body.empty()) {
      msg << ": " << summarizeBodyForError(httpResponse.body);
    }
    throw std::runtime_error(msg.str());
  }

  const std::string& response = httpResponse.body;

  JsonValue jsonResponse;
  try {
    jsonResponse = parseJson(response);
    LOG_INFO("StoryboardService::Generate: parsed JSON response successfully");
  } catch (const std::exception& e) {
    LOG_ERROR("StoryboardService::Generate: failed to parse JSON: " << e.what() << " response_preview="
                                                                    << summarizeBodyForError(response));
    throw std::runtime_error(std::string("Failed to parse LLM response: ") + e.what());
  }
  if (!jsonResponse.isObject()) {
    LOG_ERROR("StoryboardService::Generate: response root is not an object");
    throw std::runtime_error("LLM response root must be an object");
  }
  const auto& choices = jsonResponse.requireObjectMember("choices");
  if (!choices.isArray() || choices.array.empty()) {
    LOG_ERROR("StoryboardService::Generate: choices array missing or empty");
    throw std::runtime_error("LLM response missing choices array");
  }

  LOG_INFO("StoryboardService::Generate: found choices array with " << choices.array.size() << " items");

  const JsonValue* firstChoice = nullptr;
  for (const auto& choice : choices.array) {
    if (choice.isObject()) {
      firstChoice = &choice;
      break;
    }
  }
  if (!firstChoice) {
    throw std::runtime_error("LLM response choices array did not contain an object");
  }

  const JsonValue* message = nullptr;
  if (firstChoice->isObject()) {
    auto it = firstChoice->object.find("message");
    if (it != firstChoice->object.end() && it->second.isObject()) {
      message = &it->second;
    }
  }

  const JsonValue* structuredOutput = nullptr;
  if (message) {
    auto it = message->object.find("structured_output");
    if (it != message->object.end()) {
      structuredOutput = &it->second;
      LOG_INFO("StoryboardService::Generate: found structured_output in message");
    }
  }
  if (!structuredOutput && firstChoice->isObject()) {
    auto it = firstChoice->object.find("structured_output");
    if (it != firstChoice->object.end()) {
      structuredOutput = &it->second;
      LOG_INFO("StoryboardService::Generate: found structured_output in firstChoice");
    }
  }
  if (!structuredOutput) {
    auto it = jsonResponse.object.find("structured_output");
    if (it != jsonResponse.object.end()) {
      structuredOutput = &it->second;
      LOG_INFO("StoryboardService::Generate: found structured_output in root");
    }
  }

  if (!structuredOutput) {
    LOG_WARN("StoryboardService::Generate: structured_output not found, will try to parse assistant content");
  }

  std::string assistantContent;
  if (message) {
    auto it = message->object.find("content");
    if (it != message->object.end() && it->second.isString()) {
      assistantContent = it->second.string;
    }
  }
  if (assistantContent.empty() && firstChoice->isObject()) {
    auto it = firstChoice->object.find("text");
    if (it != firstChoice->object.end() && it->second.isString()) {
      assistantContent = it->second.string;
    }
  }

  JsonValue   storyboardPayload;
  std::string normalizedResponse;
  if (structuredOutput) {
    LOG_INFO("StoryboardService::Generate: processing structured_output type="
             << (structuredOutput->isObject()   ? "object"
                 : structuredOutput->isString() ? "string"
                                                : "other"));
    if (structuredOutput->isObject()) {
      storyboardPayload = *structuredOutput;
      // Map main_prompt to prompt in scene_ref if needed
      if (storyboardPayload.isObject()) {
        auto it = storyboardPayload.object.find("scene_ref");
        if (it != storyboardPayload.object.end() && it->second.isObject()) {
          auto& sceneRef     = it->second.object;
          auto  mainPromptIt = sceneRef.find("main_prompt");
          if (mainPromptIt != sceneRef.end() && sceneRef.find("prompt") == sceneRef.end()) {
            LOG_INFO(
                "StoryboardService::Generate: mapping main_prompt to prompt in structured_output object");
            sceneRef["prompt"] = mainPromptIt->second;
          }
        }
        // Map visual_prompt to prompt in characters if needed
        auto charsIt = storyboardPayload.object.find("characters");
        if (charsIt != storyboardPayload.object.end() && charsIt->second.isArray()) {
          LOG_INFO(
              "StoryboardService::Generate: checking characters for visual_prompt -> prompt mapping in "
              "structured_output object");
          for (auto& charEntry : charsIt->second.array) {
            if (charEntry.isObject()) {
              auto visualPromptIt = charEntry.object.find("visual_prompt");
              if (visualPromptIt != charEntry.object.end() &&
                  charEntry.object.find("prompt") == charEntry.object.end()) {
                LOG_INFO("StoryboardService::Generate: mapping visual_prompt to prompt in character");
                charEntry.object["prompt"] = visualPromptIt->second;
              }
            }
          }
        }
      }
      normalizedResponse = dumpJson(storyboardPayload);
    } else if (structuredOutput->isString()) {
      auto trimmed = trim(structuredOutput->string);
      LOG_INFO("StoryboardService::Generate: parsing structured_output string len=" << trimmed.size());

      // Remove markdown code block wrapper if present (```json ... ``` or ``` ... ```)
      size_t codeBlockStart = trimmed.find("```");
      if (codeBlockStart != std::string::npos) {
        LOG_INFO("StoryboardService::Generate: removing markdown code block wrapper from structured_output");
        // Find the end of the opening ``` (could be ```json, ```, etc.)
        size_t startPos = trimmed.find('\n', codeBlockStart);
        if (startPos != std::string::npos) {
          startPos++;  // Skip the newline
        } else {
          // No newline after ```, try to find where code starts
          startPos = codeBlockStart;
          while (startPos < trimmed.size() && trimmed[startPos] != '\n' && trimmed[startPos] != '{' &&
                 trimmed[startPos] != '[') {
            startPos++;
          }
        }
        // Find the closing ```
        size_t endPos = trimmed.rfind("```");
        if (endPos != std::string::npos && endPos > startPos) {
          trimmed = trimmed.substr(startPos, endPos - startPos);
          trimmed = trim(trimmed);
        }
      }

      // Remove any text before JSON (reasoning, explanations, etc.)
      size_t jsonStart = std::string::npos;
      for (size_t i = 0; i < trimmed.size(); ++i) {
        if (trimmed[i] == '{' || trimmed[i] == '[') {
          jsonStart = i;
          break;
        }
      }

      if (jsonStart != std::string::npos && jsonStart > 0) {
        LOG_INFO("StoryboardService::Generate: removing "
                 << jsonStart << " characters before JSON start in structured_output");
        trimmed = trimmed.substr(jsonStart);
        trimmed = trim(trimmed);
      }

      try {
        storyboardPayload = parseJson(trimmed);
        // Map main_prompt to prompt in scene_ref if needed
        if (storyboardPayload.isObject()) {
          auto it = storyboardPayload.object.find("scene_ref");
          if (it != storyboardPayload.object.end() && it->second.isObject()) {
            auto& sceneRef     = it->second.object;
            auto  mainPromptIt = sceneRef.find("main_prompt");
            if (mainPromptIt != sceneRef.end() && sceneRef.find("prompt") == sceneRef.end()) {
              LOG_INFO("StoryboardService::Generate: mapping main_prompt to prompt in structured_output");
              sceneRef["prompt"] = mainPromptIt->second;
            }
          }
          // Map visual_prompt to prompt in characters if needed
          auto charsIt = storyboardPayload.object.find("characters");
          if (charsIt != storyboardPayload.object.end() && charsIt->second.isArray()) {
            LOG_INFO(
                "StoryboardService::Generate: checking characters for visual_prompt -> prompt mapping in "
                "structured_output");
            for (auto& charEntry : charsIt->second.array) {
              if (charEntry.isObject()) {
                auto visualPromptIt = charEntry.object.find("visual_prompt");
                if (visualPromptIt != charEntry.object.end() &&
                    charEntry.object.find("prompt") == charEntry.object.end()) {
                  LOG_INFO("StoryboardService::Generate: mapping visual_prompt to prompt in character");
                  charEntry.object["prompt"] = visualPromptIt->second;
                }
              }
            }
          }
        }
      } catch (const std::exception& e) {
        LOG_ERROR("StoryboardService::Generate: structured_output string is not valid JSON: " << e.what());
        throw std::runtime_error(std::string("structured_output was not valid JSON: ") + e.what());
      }
      normalizedResponse = dumpJson(storyboardPayload);
    } else {
      LOG_ERROR("StoryboardService::Generate: structured_output has invalid type");
      throw std::runtime_error("structured_output must be an object or string");
    }
  } else {
    LOG_INFO("StoryboardService::Generate: using assistant content len=" << assistantContent.size());
    LOG_INFO("StoryboardService::Generate: assistant content (first 2000 chars): " << assistantContent.substr(
                 0, std::min<size_t>(2000, assistantContent.size())));
    if (assistantContent.empty()) {
      LOG_ERROR("StoryboardService::Generate: assistant content is empty");
      throw std::runtime_error("LLM response did not contain assistant content");
    }
    auto trimmedContent = trim(assistantContent);
    LOG_INFO("StoryboardService::Generate: trimmed content (first 2000 chars): " << trimmedContent.substr(
                 0, std::min<size_t>(2000, trimmedContent.size())));

    // Remove markdown code block wrapper if present (```json ... ``` or ``` ... ```)
    size_t codeBlockStart = trimmedContent.find("```");
    if (codeBlockStart != std::string::npos) {
      LOG_INFO("StoryboardService::Generate: removing markdown code block wrapper");
      // Find the end of the opening ``` (could be ```json, ```, etc.)
      size_t startPos = trimmedContent.find('\n', codeBlockStart);
      if (startPos != std::string::npos) {
        startPos++;  // Skip the newline
      } else {
        // No newline after ```, try to find where code starts
        startPos = codeBlockStart;
        while (startPos < trimmedContent.size() && trimmedContent[startPos] != '\n' &&
               trimmedContent[startPos] != '{' && trimmedContent[startPos] != '[') {
          startPos++;
        }
      }
      // Find the closing ```
      size_t endPos = trimmedContent.rfind("```");
      if (endPos != std::string::npos && endPos > startPos) {
        trimmedContent = trimmedContent.substr(startPos, endPos - startPos);
        trimmedContent = trim(trimmedContent);
      }
    }

    // Remove any text before JSON (reasoning, explanations, etc.)
    // Find the first '{' or '[' which should be the start of JSON
    size_t jsonStart = std::string::npos;
    for (size_t i = 0; i < trimmedContent.size(); ++i) {
      if (trimmedContent[i] == '{' || trimmedContent[i] == '[') {
        jsonStart = i;
        break;
      }
    }

    if (jsonStart != std::string::npos && jsonStart > 0) {
      LOG_INFO("StoryboardService::Generate: removing " << jsonStart << " characters before JSON start");
      LOG_INFO("StoryboardService::Generate: removed text: " << trimmedContent.substr(
                   0, std::min<size_t>(500, jsonStart)));
      trimmedContent = trimmedContent.substr(jsonStart);
      trimmedContent = trim(trimmedContent);
    }

    LOG_INFO("StoryboardService::Generate: final JSON to parse (first 2000 chars): " << trimmedContent.substr(
                 0, std::min<size_t>(2000, trimmedContent.size())));

    try {
      storyboardPayload = parseJson(trimmedContent);
      LOG_INFO("StoryboardService::Generate: JSON parsed successfully, dumping structure");
      // Log the structure of parsed JSON
      if (storyboardPayload.isObject()) {
        LOG_INFO("StoryboardService::Generate: parsed JSON is object with keys: ");
        for (const auto& [key, value] : storyboardPayload.object) {
          LOG_INFO("StoryboardService::Generate:   - " << key << " (type="
                                                       << (value.isObject()   ? "object"
                                                           : value.isArray()  ? "array"
                                                           : value.isString() ? "string"
                                                                              : "other")
                                                       << ")");
          if (key == "scene_ref" && value.isObject()) {
            LOG_INFO("StoryboardService::Generate: scene_ref keys: ");
            for (const auto& [skey, svalue] : value.object) {
              LOG_INFO("StoryboardService::Generate:     - " << skey);
            }
            // Map main_prompt to prompt if needed
            auto& sceneRef = storyboardPayload.object["scene_ref"];
            if (sceneRef.isObject()) {
              auto it = sceneRef.object.find("main_prompt");
              if (it != sceneRef.object.end() && sceneRef.object.find("prompt") == sceneRef.object.end()) {
                LOG_INFO("StoryboardService::Generate: mapping main_prompt to prompt");
                sceneRef.object["prompt"] = it->second;
              }
            }
          }
          // Map visual_prompt to prompt in characters if needed
          if (key == "characters" && value.isArray()) {
            LOG_INFO("StoryboardService::Generate: checking characters for visual_prompt -> prompt mapping");
            auto& characters = storyboardPayload.object["characters"];
            if (characters.isArray()) {
              for (auto& charEntry : characters.array) {
                if (charEntry.isObject()) {
                  auto visualPromptIt = charEntry.object.find("visual_prompt");
                  if (visualPromptIt != charEntry.object.end() &&
                      charEntry.object.find("prompt") == charEntry.object.end()) {
                    LOG_INFO("StoryboardService::Generate: mapping visual_prompt to prompt in character");
                    charEntry.object["prompt"] = visualPromptIt->second;
                  }
                }
              }
            }
          }
        }
      }
    } catch (const std::exception& e) {
      LOG_ERROR("StoryboardService::Generate: assistant content is not valid JSON: "
                << e.what() << " content_preview="
                << trimmedContent.substr(0, std::min<size_t>(200, trimmedContent.size())));
      throw std::runtime_error(std::string("Assistant content was not valid JSON: ") + e.what());
    }
    normalizedResponse = dumpJson(storyboardPayload);
  }

  LOG_INFO("StoryboardService::Generate: validating structured plan");
  LOG_INFO("StoryboardService::Generate: normalized response (first 2000 chars): "
           << normalizedResponse.substr(0, std::min<size_t>(2000, normalizedResponse.size())));
  try {
    validateStructuredPlan(storyboardPayload);
    LOG_INFO("StoryboardService::Generate: validation passed");
  } catch (const std::exception& e) {
    LOG_ERROR("StoryboardService::Generate: validation failed: " << e.what());
    LOG_ERROR("StoryboardService::Generate: failed JSON structure (first 3000 chars): "
              << normalizedResponse.substr(0, std::min<size_t>(3000, normalizedResponse.size())));
    throw;
  }

  Result result;
  result.prompt      = prompt;
  result.rawResponse = normalizedResponse;
  result.storyboardJson.push_back(normalizedResponse);

  return result;
}
