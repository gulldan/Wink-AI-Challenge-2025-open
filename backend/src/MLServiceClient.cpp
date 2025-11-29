#include "MLServiceClient.h"

#include <cctype>
#include <chrono>
#include <curl/curl.h>
#include <functional>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>

#include "utils/HttpClient.h"
#include "utils/JsonUtils.h"

namespace {

// Use common json_escape from utils
using utils::json_escape;

void skipWhitespace(const std::string& text, std::size_t& pos) {
  while (pos < text.size() && std::isspace(static_cast<unsigned char>(text[pos]))) {
    ++pos;
  }
}

bool parseStringLiteral(const std::string& text, std::size_t& pos, std::string& out) {
  if (pos >= text.size() || text[pos] != '"') {
    return false;
  }
  ++pos;
  std::string value;
  while (pos < text.size()) {
    char c = text[pos++];
    if (c == '\\') {
      if (pos >= text.size())
        break;
      char esc = text[pos++];
      switch (esc) {
        case '"':
        case '\\':
        case '/':
          value.push_back(esc);
          break;
        case 'b':
          value.push_back('\b');
          break;
        case 'f':
          value.push_back('\f');
          break;
        case 'n':
          value.push_back('\n');
          break;
        case 'r':
          value.push_back('\r');
          break;
        case 't':
          value.push_back('\t');
          break;
        default:
          value.push_back(esc);
          break;
      }
    } else if (c == '"') {
      out = value;
      return true;
    } else {
      value.push_back(c);
    }
  }
  return false;
}

bool parseNumberLiteral(const std::string& text, std::size_t& pos, double& out) {
  skipWhitespace(text, pos);
  std::size_t start     = pos;
  bool        seenDigit = false;
  while (pos < text.size()) {
    char c = text[pos];
    if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
      seenDigit = true;
      ++pos;
    } else {
      break;
    }
  }
  if (!seenDigit) {
    return false;
  }
  try {
    out = std::stod(text.substr(start, pos - start));
    return true;
  } catch (...) {
    return false;
  }
}

std::vector<MLServiceClient::StyleInfo> parseStylesResponse(const std::string& json) {
  std::vector<MLServiceClient::StyleInfo> styles;
  const auto                              stylesPos = json.find("\"styles\"");
  if (stylesPos == std::string::npos) {
    return styles;
  }
  std::size_t pos = json.find('{', stylesPos);
  if (pos == std::string::npos) {
    return styles;
  }
  ++pos;
  while (pos < json.size()) {
    skipWhitespace(json, pos);
    if (pos >= json.size())
      break;
    if (json[pos] == '}') {
      // Skip closing brace before breaking
      (void)++pos;
      break;
    }
    std::string styleId;
    if (!parseStringLiteral(json, pos, styleId)) {
      break;
    }
    skipWhitespace(json, pos);
    if (pos >= json.size() || json[pos] != ':') {
      break;
    }
    ++pos;
    skipWhitespace(json, pos);
    if (pos >= json.size() || json[pos] != '{') {
      break;
    }
    ++pos;
    std::string label;
    std::string prompt;
    while (pos < json.size()) {
      skipWhitespace(json, pos);
      if (pos >= json.size())
        break;
      if (json[pos] == '}') {
        ++pos;
        break;
      }
      std::string fieldName;
      if (!parseStringLiteral(json, pos, fieldName)) {
        break;
      }
      skipWhitespace(json, pos);
      if (pos >= json.size() || json[pos] != ':') {
        break;
      }
      ++pos;
      skipWhitespace(json, pos);
      std::string fieldValue;
      if (pos < json.size() && json[pos] == '"') {
        if (!parseStringLiteral(json, pos, fieldValue)) {
          break;
        }
      } else {
        std::size_t valueStart = pos;
        while (pos < json.size() && json[pos] != ',' && json[pos] != '}') {
          ++pos;
        }
        fieldValue = json.substr(valueStart, pos - valueStart);
      }
      if (fieldName == "label") {
        label = fieldValue;
      } else if (fieldName == "prompt") {
        prompt = fieldValue;
      }
      skipWhitespace(json, pos);
      if (pos < json.size() && json[pos] == ',') {
        ++pos;
      }
    }
    if (!styleId.empty()) {
      MLServiceClient::StyleInfo info;
      info.id     = styleId;
      info.label  = label;
      info.prompt = prompt;
      styles.push_back(info);
    }
    skipWhitespace(json, pos);
    if (pos < json.size() && json[pos] == ',') {
      ++pos;
    }
  }
  return styles;
}

std::vector<MLServiceClient::QualityProfile> parseQualityProfilesResponse(const std::string& json) {
  std::vector<MLServiceClient::QualityProfile> profiles;
  const auto                                   qualitiesPos = json.find("\"qualities\"");
  if (qualitiesPos == std::string::npos) {
    return profiles;
  }
  std::size_t pos = json.find('{', qualitiesPos);
  if (pos == std::string::npos) {
    return profiles;
  }
  ++pos;
  while (pos < json.size()) {
    skipWhitespace(json, pos);
    if (pos >= json.size())
      break;
    if (json[pos] == '}') {
      // Skip closing brace before breaking
      (void)++pos;
      break;
    }
    std::string profileId;
    if (!parseStringLiteral(json, pos, profileId)) {
      break;
    }
    skipWhitespace(json, pos);
    if (pos >= json.size() || json[pos] != ':') {
      break;
    }
    ++pos;
    skipWhitespace(json, pos);
    if (pos >= json.size() || json[pos] != '{') {
      break;
    }
    ++pos;
    MLServiceClient::QualityProfile profile;
    profile.id = profileId;
    while (pos < json.size()) {
      skipWhitespace(json, pos);
      if (pos >= json.size())
        break;
      if (json[pos] == '}') {
        ++pos;
        break;
      }
      std::string fieldName;
      if (!parseStringLiteral(json, pos, fieldName)) {
        break;
      }
      skipWhitespace(json, pos);
      if (pos >= json.size() || json[pos] != ':') {
        break;
      }
      ++pos;
      skipWhitespace(json, pos);
      if (fieldName == "label" || fieldName == "description") {
        std::string value;
        if (!parseStringLiteral(json, pos, value)) {
          break;
        }
        if (fieldName == "label") {
          profile.label = value;
        } else {
          profile.description = value;
        }
      } else if (fieldName == "width" || fieldName == "height" || fieldName == "num_inference_steps" ||
                 fieldName == "true_cfg_scale") {
        double numericValue = 0.0;
        if (!parseNumberLiteral(json, pos, numericValue)) {
          break;
        }
        if (fieldName == "width") {
          profile.width = static_cast<int>(numericValue);
        } else if (fieldName == "height") {
          profile.height = static_cast<int>(numericValue);
        } else if (fieldName == "num_inference_steps") {
          profile.numInferenceSteps = static_cast<int>(numericValue);
        } else if (fieldName == "true_cfg_scale") {
          profile.trueCfgScale = numericValue;
        }
      } else {
        while (pos < json.size() && json[pos] != ',' && json[pos] != '}') {
          ++pos;
        }
      }
      skipWhitespace(json, pos);
      if (pos < json.size() && json[pos] == ',') {
        ++pos;
      }
    }
    profiles.push_back(profile);
    skipWhitespace(json, pos);
    if (pos < json.size() && json[pos] == ',') {
      ++pos;
    }
  }
  return profiles;
}

// Extract string array from JSON
std::vector<std::string> extractImageArray(const std::string& json) {
  std::vector<std::string> result;
  size_t                   imagesPos = json.find("\"images\":");
  if (imagesPos == std::string::npos)
    return result;

  size_t arrayStart = json.find('[', imagesPos);
  if (arrayStart == std::string::npos)
    return result;

  int    depth    = 0;
  size_t arrayEnd = arrayStart;
  for (size_t i = arrayStart; i < json.size(); ++i) {
    if (json[i] == '[')
      depth++;
    else if (json[i] == ']') {
      depth--;
      if (depth == 0) {
        arrayEnd = i;
        break;
      }
    }
  }

  if (arrayEnd == arrayStart)
    return result;

  std::string arrayContent = json.substr(arrayStart + 1, arrayEnd - arrayStart - 1);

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

// Extract integer from JSON field
int extractIntField(const std::string& json, const std::string& key, int defaultValue = 0) {
  std::string searchKey = "\"" + key + "\":";
  size_t      keyPos    = json.find(searchKey);
  if (keyPos == std::string::npos)
    return defaultValue;

  size_t numStart = keyPos + searchKey.size();
  while (numStart < json.size() && std::isspace(json[numStart])) numStart++;

  size_t numEnd = numStart;
  while (numEnd < json.size() && (std::isdigit(json[numEnd]) || json[numEnd] == '-')) numEnd++;

  if (numEnd > numStart) {
    try {
      return std::stoi(json.substr(numStart, numEnd - numStart));
    } catch (...) {
      return defaultValue;
    }
  }

  return defaultValue;
}

// Helper functions for curl (still needed for multipart requests in Edit/Angle)
size_t curlWrite(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* buffer = static_cast<std::string*>(userdata);
  buffer->append(ptr, size * nmemb);
  return size * nmemb;
}

std::string joinPath(const std::string& base, const std::string& path) {
  if (base.empty())
    return path;
  if (path.empty())
    return base;
  if (base.back() == '/' && path.front() == '/') {
    return base + path.substr(1);
  }
  if (base.back() != '/' && path.front() != '/') {
    return base + "/" + path;
  }
  return base + path;
}

}  // namespace

MLServiceClient::MLServiceClient(Config cfg)
    : cfg_(std::move(cfg)),
      httpClient_(utils::HttpClient::Config{cfg_.baseUrl, cfg_.timeoutSeconds, "wink-ml-client/1.0"}) {
  // HttpClient handles curl initialization
}

static MLServiceClient::Result retryWithBackoff(const std::function<MLServiceClient::Result()>& operation,
                                                int maxAttempts = 3, int initialDelayMs = 1000) {
  MLServiceClient::Result lastResult{};
  lastResult.success = false;
  lastResult.width   = 0;
  lastResult.height  = 0;

  for (int attempt = 1; attempt <= maxAttempts; ++attempt) {
    lastResult = operation();

    if (lastResult.success) {
      return lastResult;
    }

    // Don't retry on validation errors
    if (lastResult.errorMessage.find("must not be empty") != std::string::npos ||
        lastResult.errorMessage.find("INVALID_ARGUMENT") != std::string::npos) {
      return lastResult;
    }

    if (attempt < maxAttempts) {
      int delayMs = initialDelayMs * (1 << (attempt - 1));  // Exponential backoff
      std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
    }
  }

  return lastResult;
}

MLServiceClient::Result MLServiceClient::Generate(const GenerateRequest& request) const {
  return retryWithBackoff([this, &request]() {
    Result result{};
    result.success = false;
    result.width   = 0;
    result.height  = 0;

    if (request.prompt.empty()) {
      result.errorMessage = "prompt must not be empty";
      return result;
    }

    // Build JSON request
    std::ostringstream body;
    body << "{";
    body << "\"prompts\":[\"" << json_escape(request.prompt) << "\"],";
    body << "\"num_images_per_prompt\":1,";
    if (!request.style.empty()) {
      body << "\"style\":\"" << json_escape(request.style) << "\",";
    }
    if (!request.negativePrompt.empty()) {
      body << "\"negative_prompt\":\"" << json_escape(request.negativePrompt) << "\",";
    }
    if (request.width > 0) {
      body << "\"width\":" << request.width << ",";
    }
    if (request.height > 0) {
      body << "\"height\":" << request.height << ",";
    }
    body << "\"num_inference_steps\":" << request.numInferenceSteps << ",";
    body << "\"true_cfg_scale\":" << request.trueCfgScale << ",";
    if (request.seed >= 0) {
      body << "\"seed\":" << request.seed << ",";
    }
    body << "\"output_format\":\"base64\",";
    body << "\"return_metadata\":true";
    body << "}";

    const auto bodyStr = body.str();

    // Use HttpClient instead of direct curl calls
    utils::HttpClient::Request httpReq;
    httpReq.method      = "POST";
    httpReq.path        = "/generate";
    httpReq.body        = bodyStr;
    httpReq.contentType = "application/json";

    auto httpResponse = httpClient_.Execute(httpReq);

    if (!httpResponse.success) {
      result.errorMessage = httpResponse.errorMessage;
      return result;
    }

    // Parse response
    result.imagesBase64 = extractImageArray(httpResponse.body);
    if (result.imagesBase64.empty()) {
      result.errorMessage = "No images in ML service response";
      return result;
    }

    result.width   = extractIntField(httpResponse.body, "width", 512);
    result.height  = extractIntField(httpResponse.body, "height", 512);
    result.success = true;

    return result;
  });
}

MLServiceClient::Result MLServiceClient::Edit(const EditRequest& request) const {
  return retryWithBackoff([this, &request]() {
    Result result{};
    result.success = false;
    result.width   = 0;
    result.height  = 0;

    if (request.prompt.empty()) {
      result.errorMessage = "prompt must not be empty";
      return result;
    }
    if (request.baseImageData.empty()) {
      result.errorMessage = "base image must not be empty";
      return result;
    }

    const auto url = joinPath(cfg_.baseUrl, "/edit");

    CURL* raw = curl_easy_init();
    if (!raw) {
      result.errorMessage = "failed to initialise curl";
      return result;
    }
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(raw, &curl_easy_cleanup);

    curl_mime* mime         = curl_mime_init(curl.get());
    auto       addTextField = [&](const char* name, const std::string& value) {
      curl_mimepart* part = curl_mime_addpart(mime);
      curl_mime_name(part, name);
      curl_mime_data(part, value.c_str(), CURL_ZERO_TERMINATED);
    };

    // Add photo (base image)
    {
      curl_mimepart* part = curl_mime_addpart(mime);
      curl_mime_name(part, "photo");
      curl_mime_filename(part, "photo.png");
      curl_mime_type(part, "image/png");
      curl_mime_data(part, reinterpret_cast<const char*>(request.baseImageData.data()),
                     request.baseImageData.size());
    }

    addTextField("prompt", request.prompt);

    if (!request.negativePrompt.empty()) {
      addTextField("negative_prompt", request.negativePrompt);
    }

    std::string numImagesStr = std::to_string(request.numImages);
    addTextField("num_images", numImagesStr);

    if (request.numInferenceSteps > 0) {
      std::string stepsStr = std::to_string(request.numInferenceSteps);
      addTextField("num_inference_steps", stepsStr);
    }

    if (request.trueCfgScale > 0) {
      std::ostringstream cfgStr;
      cfgStr << request.trueCfgScale;
      addTextField("true_cfg_scale", cfgStr.str());
    }

    if (request.seed >= 0) {
      std::string seedStr = std::to_string(request.seed);
      addTextField("seed", seedStr);
    }

    addTextField("output_format", "base64");

    std::string response;
    curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_MIMEPOST, mime);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, curlWrite);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, cfg_.timeoutSeconds);
    curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "wink-ml-client/1.0");
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);

    CURLcode res      = curl_easy_perform(curl.get());
    long     httpCode = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &httpCode);

    curl_mime_free(mime);

    if (res != CURLE_OK) {
      result.errorMessage = std::string("ML service request failed: ") + curl_easy_strerror(res);
      return result;
    }
    if (httpCode < 200 || httpCode >= 300) {
      std::ostringstream msg;
      msg << "ML service returned HTTP " << httpCode;
      if (!response.empty()) {
        msg << ": " << response.substr(0, 256);
      }
      result.errorMessage = msg.str();
      return result;
    }

    // Parse response
    result.imagesBase64 = extractImageArray(response);
    if (result.imagesBase64.empty()) {
      result.errorMessage = "No images in ML service response";
      return result;
    }

    result.width   = extractIntField(response, "width", 512);
    result.height  = extractIntField(response, "height", 512);
    result.success = true;

    return result;
  });
}

MLServiceClient::Result MLServiceClient::Angle(const AngleRequest& request) const {
  return retryWithBackoff([this, &request]() {
    Result result{};
    result.success = false;
    result.width   = 0;
    result.height  = 0;

    if (request.baseImageData.empty()) {
      result.errorMessage = "base image must not be empty";
      return result;
    }

    // Build prompt from parameters or use provided prompt
    std::string effectivePrompt = request.prompt;
    if (effectivePrompt.empty()) {
      std::ostringstream promptBuilder;
      if (request.rotateDeg > 0) {
        promptBuilder << "Rotate the camera " << request.rotateDeg << " degrees to the left. ";
      } else if (request.rotateDeg < 0) {
        promptBuilder << "Rotate the camera " << (-request.rotateDeg) << " degrees to the right. ";
      }
      if (request.moveForward > 5) {
        promptBuilder << "Turn the camera to a close-up. ";
      } else if (request.moveForward >= 1) {
        promptBuilder << "Move the camera forward. ";
      }
      if (request.verticalTilt <= -1) {
        promptBuilder << "Turn the camera to a top-down view. ";
      } else if (request.verticalTilt >= 1) {
        promptBuilder << "Move the camera down. ";
      }
      effectivePrompt = promptBuilder.str();
    }

    if (effectivePrompt.empty()) {
      result.errorMessage = "either prompt or camera parameters must be provided";
      return result;
    }

    const auto url = joinPath(cfg_.baseUrl, "/angle");

    CURL* raw = curl_easy_init();
    if (!raw) {
      result.errorMessage = "failed to initialise curl";
      return result;
    }
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(raw, &curl_easy_cleanup);

    curl_mime* mime         = curl_mime_init(curl.get());
    auto       addTextField = [&](const char* name, const std::string& value) {
      curl_mimepart* part = curl_mime_addpart(mime);
      curl_mime_name(part, name);
      curl_mime_data(part, value.c_str(), CURL_ZERO_TERMINATED);
    };

    {
      curl_mimepart* part = curl_mime_addpart(mime);
      curl_mime_name(part, "photo");
      curl_mime_filename(part, "photo.png");
      curl_mime_type(part, "image/png");
      curl_mime_data(part, reinterpret_cast<const char*>(request.baseImageData.data()),
                     request.baseImageData.size());
    }

    addTextField("prompt", effectivePrompt);
    addTextField("rotate_deg", std::to_string(request.rotateDeg));
    addTextField("move_forward", std::to_string(request.moveForward));
    addTextField("vertical_tilt", std::to_string(request.verticalTilt));
    {
      std::ostringstream oss;
      oss << request.loraWeight;
      addTextField("lora_weight", oss.str());
    }

    if (!request.negativePrompt.empty()) {
      addTextField("negative_prompt", request.negativePrompt);
    }

    addTextField("num_images", std::to_string(request.numImages));

    if (request.numInferenceSteps > 0) {
      addTextField("num_inference_steps", std::to_string(request.numInferenceSteps));
    }

    if (request.trueCfgScale > 0) {
      std::ostringstream cfgStr;
      cfgStr << request.trueCfgScale;
      addTextField("true_cfg_scale", cfgStr.str());
    }

    if (request.seed >= 0) {
      addTextField("seed", std::to_string(request.seed));
    }

    addTextField("output_format", "base64");

    std::string response;
    curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl.get(), CURLOPT_MIMEPOST, mime);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, curlWrite);
    curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, cfg_.timeoutSeconds);
    curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, "wink-ml-client/1.0");
    curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);

    CURLcode res      = curl_easy_perform(curl.get());
    long     httpCode = 0;
    curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &httpCode);

    curl_mime_free(mime);

    if (res != CURLE_OK) {
      result.errorMessage = std::string("ML service request failed: ") + curl_easy_strerror(res);
      return result;
    }
    if (httpCode < 200 || httpCode >= 300) {
      std::ostringstream msg;
      msg << "ML service returned HTTP " << httpCode;
      if (!response.empty()) {
        msg << ": " << response.substr(0, 256);
      }
      result.errorMessage = msg.str();
      return result;
    }

    // Parse response
    result.imagesBase64 = extractImageArray(response);
    if (result.imagesBase64.empty()) {
      result.errorMessage = "No images in ML service response";
      return result;
    }

    result.width   = extractIntField(response, "width", 512);
    result.height  = extractIntField(response, "height", 512);
    result.success = true;

    return result;
  });
}

std::vector<MLServiceClient::StyleInfo> MLServiceClient::ListStyles() const {
  auto httpResponse = httpClient_.Get("/styles");
  if (!httpResponse.success) {
    return {};
  }
  return parseStylesResponse(httpResponse.body);
}

MLServiceClient::ProfileBundle MLServiceClient::ListProfiles() const {
  auto httpResponse = httpClient_.Get("/profiles");
  if (!httpResponse.success) {
    return {};
  }
  ProfileBundle bundle;
  bundle.styles    = parseStylesResponse(httpResponse.body);
  bundle.qualities = parseQualityProfilesResponse(httpResponse.body);
  return bundle;
}

bool MLServiceClient::IsHealthy() const {
  return httpClient_.IsHealthy();
}
