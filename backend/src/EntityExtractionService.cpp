#include "EntityExtractionService.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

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

std::string buildUserPrompt(const EntityExtractionService::Config& cfg, const std::string& sceneText) {
  if (cfg.promptTemplate.empty()) {
    throw std::runtime_error("entity extraction prompt template is empty");
  }
  std::string prompt(cfg.promptTemplate);
  auto        pos = prompt.find(kScenePlaceholder);
  if (pos != std::string::npos) {
    prompt.replace(pos, kScenePlaceholder.size(), sceneText);
  } else {
    prompt.append("\n\n");
    prompt.append(sceneText);
  }
  return prompt;
}

std::string buildResponseFormat(const EntityExtractionService::Config& cfg) {
  if (cfg.structuredOutputSchema.empty()) {
    throw std::runtime_error("entity extraction structured_output schema is empty");
  }
  std::string out = "\"response_format\":";
  out.append(cfg.structuredOutputSchema);
  return out;
}

std::string buildRequestBody(const EntityExtractionService::Config& cfg, const std::string& prompt) {
  std::ostringstream body;
  body << "{";
  body << "\"model\":\"" << json_escape(cfg.model) << "\",";
  body << "\"temperature\":" << cfg.temperature << ",";
  const int maxTokens = cfg.maxTokens > 0 ? cfg.maxTokens : 1024;
  body << "\"max_tokens\":" << maxTokens << ",";
  body << "\"messages\":[";
  if (cfg.systemPrompt.empty()) {
    throw std::runtime_error("entity extraction system prompt is empty");
  }
  body << "{\"role\":\"system\",\"content\":\"" << json_escape(cfg.systemPrompt) << "\"},";
  body << "{\"role\":\"user\",\"content\":\"" << json_escape(prompt) << "\"}";
  body << "],";
  body << buildResponseFormat(cfg);
  body << "}";
  return body.str();
}

size_t curlWrite(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* buffer = static_cast<std::string*>(userdata);
  buffer->append(ptr, size * nmemb);
  return size * nmemb;
}

std::string joinBaseAndPath(const std::string& base, const std::string& path) {
  if (base.empty()) {
    return path;
  }
  if (path.empty()) {
    return base;
  }
  std::string result = base;
  if (result.back() == '/' && path.front() == '/') {
    result.pop_back();
  } else if (result.back() != '/' && path.front() != '/') {
    result.push_back('/');
  }
  return result + path;
}

// Simple JSON string array extractor
std::vector<std::string> extractStringArray(const std::string& json_str, std::string_view key_name) {
  std::vector<std::string> result;
  std::string              searchKey = "\"" + std::string(key_name) + "\":";
  size_t                   keyPos    = json_str.find(searchKey);
  if (keyPos == std::string::npos)
    return result;

  size_t arrayStart = json_str.find('[', keyPos);
  if (arrayStart == std::string::npos)
    return result;

  int    depth    = 0;
  size_t arrayEnd = arrayStart;
  for (size_t i = arrayStart; i < json_str.size(); ++i) {
    if (json_str[i] == '[')
      depth++;
    else if (json_str[i] == ']') {
      depth--;
      if (depth == 0) {
        arrayEnd = i;
        break;
      }
    }
  }

  if (arrayEnd == arrayStart)
    return result;

  std::string arrayContent = json_str.substr(arrayStart + 1, arrayEnd - arrayStart - 1);

  // Extract strings from array
  size_t pos = 0;
  while (pos < arrayContent.size()) {
    size_t strStart = arrayContent.find('"', pos);
    if (strStart == std::string::npos)
      break;
    strStart++;

    size_t strEnd = strStart;
    while (strEnd < arrayContent.size()) {
      if (arrayContent[strEnd] == '"' && (strEnd == 0 || arrayContent[strEnd - 1] != '\\'))
        break;
      strEnd++;
    }

    if (strEnd > strStart) {
      result.push_back(arrayContent.substr(strStart, strEnd - strStart));
    }
    pos = strEnd + 1;
  }

  return result;
}

// Simple JSON string field extractor
std::string extractStringField(const std::string& json_str, std::string_view key_name) {
  std::string searchKey = "\"" + std::string(key_name) + "\":";
  size_t      keyPos    = json_str.find(searchKey);
  if (keyPos == std::string::npos)
    return "";

  size_t valueStart = json_str.find('"', keyPos + searchKey.size());
  if (valueStart == std::string::npos)
    return "";
  valueStart++;

  size_t valueEnd = valueStart;
  while (valueEnd < json_str.size()) {
    if (json_str[valueEnd] == '"' && (valueEnd == 0 || json_str[valueEnd - 1] != '\\'))
      break;
    valueEnd++;
  }

  return json_str.substr(valueStart, valueEnd - valueStart);
}

}  // namespace

EntityExtractionService::EntityExtractionService(Config cfg)
    : cfg_(std::move(cfg)),
      httpClient_(utils::HttpClient::Config{cfg_.baseUrl, cfg_.timeoutSeconds > 0 ? cfg_.timeoutSeconds : 30L,
                                            "wink-entity-extraction/1.0", cfg_.apiKey}) {
  // HttpClient handles curl initialization
}

EntityExtractionService::Result EntityExtractionService::Extract(const std::string& sceneText) const {
  Result result;
  result.success = false;

  if (sceneText.empty()) {
    result.errorMessage = "sceneText must not be empty";
    return result;
  }

  const auto prompt = buildUserPrompt(cfg_, sceneText);
  const auto body   = buildRequestBody(cfg_, prompt);

  // Use HttpClient instead of direct curl calls
  utils::HttpClient::Request httpReq;
  httpReq.method      = "POST";
  httpReq.path        = cfg_.completionsPath;
  httpReq.body        = body;
  httpReq.contentType = "application/json";

  auto httpResponse = httpClient_.Execute(httpReq);

  if (!httpResponse.success) {
    std::ostringstream msg;
    msg << "LLM request returned HTTP " << httpResponse.statusCode;
    if (!httpResponse.body.empty()) {
      msg << ": " << httpResponse.body.substr(0, 256);
    }
    result.errorMessage = msg.str();
    return result;
  }

  const std::string& response = httpResponse.body;

  // Try to extract structured_output from response
  std::string structuredJson;

  // Look for "structured_output" field in response
  size_t soPos = response.find("\"structured_output\":");
  if (soPos != std::string::npos) {
    size_t jsonStart = response.find('{', soPos);
    if (jsonStart != std::string::npos) {
      int    depth   = 0;
      size_t jsonEnd = jsonStart;
      for (size_t i = jsonStart; i < response.size(); ++i) {
        if (response[i] == '{')
          depth++;
        else if (response[i] == '}') {
          depth--;
          if (depth == 0) {
            jsonEnd = i + 1;
            break;
          }
        }
      }
      if (jsonEnd > jsonStart) {
        structuredJson = response.substr(jsonStart, jsonEnd - jsonStart);
      }
    }
  }

  // Fallback: look for "content" field
  if (structuredJson.empty()) {
    size_t contentPos = response.find("\"content\":\"");
    if (contentPos != std::string::npos) {
      size_t start = contentPos + 11;  // length of "content":"
      size_t end   = response.find("\"", start);
      if (end != std::string::npos) {
        std::string content = response.substr(start, end - start);
        // Try to find JSON in content
        size_t jsonStart = content.find('{');
        if (jsonStart != std::string::npos) {
          structuredJson = content.substr(jsonStart);
        }
      }
    }
  }

  if (structuredJson.empty()) {
    result.errorMessage = "Failed to extract structured_output from LLM response";
    return result;
  }

  result.prompt      = prompt;
  result.rawResponse = structuredJson;

  // Parse extracted entities
  result.entities.characters  = extractStringArray(structuredJson, "characters");
  result.entities.locations   = extractStringArray(structuredJson, "locations");
  result.entities.props       = extractStringArray(structuredJson, "props");
  result.entities.tone        = extractStringField(structuredJson, "tone");
  result.entities.visualStyle = extractStringField(structuredJson, "visual_style");
  result.entities.timeOfDay   = extractStringField(structuredJson, "time_of_day");

  result.success = true;
  return result;
}
