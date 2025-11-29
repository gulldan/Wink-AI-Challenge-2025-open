#include <aws/core/Aws.h>
#include <aws/core/utils/UUID.h>
#include <google/protobuf/repeated_field.h>
#include <sw/redis++/redis++.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "../minio/MinioS3.h"
#include "../src/AppConfig.h"
#include "../src/AwsRuntime.h"
#include "../src/Db.h"
#include "../src/ExportJobQueue.h"
#include "../src/ImageJobQueue.h"
#include "../src/Logger.h"
#include "../src/MLServiceClient.h"
#include "../src/ParseJobQueue.h"
#include "../src/RedisClient.h"
#include "../src/StoryboardService.h"
#include "../src/TaskStorageUtils.h"
#include "../src/utils/JsonUtils.h"
#include "TaskServiceImpl.h"

using ::grpc::Status;
using ::grpc::StatusCode;
namespace fs = std::filesystem;

namespace task_service {

static std::unique_ptr<MinioS3Adapter> makeS3() {
  const auto& cfg = config::get();
  return std::make_unique<MinioS3Adapter>(cfg.minio.endpoint, cfg.minio.publicEndpoint, cfg.minio.accessKey,
                                          cfg.minio.secretKey, cfg.minio.useSsl);
}

namespace {
// Use common json_escape from utils (use full name to avoid conflicts)
std::string fidelityFromQuality(wink::v1::QualityLevel quality) {
  switch (quality) {
    case wink::v1::QUALITY_GREAT:
      return "professional";
    case wink::v1::QUALITY_OK:
      return "color";
    case wink::v1::QUALITY_BAD:
      return "sketch";
    default:
      return "sketch";
  }
}

int jobTypeFromQuality(wink::v1::QualityLevel quality) {
  switch (quality) {
    case wink::v1::QUALITY_GREAT:
      return kJobTypeImageFinal;
    case wink::v1::QUALITY_OK:
      return kJobTypeImageColor;
    case wink::v1::QUALITY_BAD:
      return kJobTypeImageSketch;
    default:
      return kJobTypeImageSketch;
  }
}

void appendStringArray(std::ostringstream& out, const char* key, const std::vector<std::string>& values) {
  out << "\"" << key << "\":[";
  for (std::size_t i = 0; i < values.size(); ++i) {
    if (i)
      out << ",";
    out << "\"" << utils::json_escape(values[i]) << "\"";
  }
  out << "]";
}

static std::string getToneKeywords(const std::string& tone) {
  if (tone.empty() || tone == "neutral")
    return "";

  std::string normalized = tone;
  std::transform(normalized.begin(), normalized.end(), normalized.begin(), ::tolower);

  if (normalized.find("dark") != std::string::npos || normalized.find("tense") != std::string::npos) {
    return "dramatic lighting, high contrast, moody atmosphere";
  }
  if (normalized.find("happy") != std::string::npos || normalized.find("bright") != std::string::npos) {
    return "bright lighting, vibrant colors, cheerful atmosphere";
  }
  if (normalized.find("suspense") != std::string::npos || normalized.find("thriller") != std::string::npos) {
    return "cinematic tension, dramatic shadows, suspenseful atmosphere";
  }
  if (normalized.find("romantic") != std::string::npos) {
    return "soft lighting, warm colors, intimate atmosphere";
  }
  if (normalized.find("action") != std::string::npos) {
    return "dynamic composition, motion blur, intense energy";
  }

  return tone + " mood";
}

static std::string getTimeKeywords(const std::string& timeOfDay) {
  if (timeOfDay.empty() || timeOfDay == "day")
    return "natural daylight";

  std::string normalized = timeOfDay;
  std::transform(normalized.begin(), normalized.end(), normalized.begin(), ::tolower);

  if (normalized.find("night") != std::string::npos) {
    return "night time, low key lighting, deep shadows";
  }
  if (normalized.find("dawn") != std::string::npos || normalized.find("sunrise") != std::string::npos) {
    return "golden hour, soft morning light, warm tones";
  }
  if (normalized.find("dusk") != std::string::npos || normalized.find("sunset") != std::string::npos) {
    return "golden hour, dramatic sunset lighting, warm orange tones";
  }
  if (normalized.find("evening") != std::string::npos) {
    return "twilight, soft ambient lighting, blue hour";
  }

  return timeOfDay;
}

static std::string buildImagePrompt(const DbScene& scene, const DbShot* shot = nullptr) {
  std::ostringstream prompt;

  // Start with main description
  if (shot && !shot->description.empty()) {
    prompt << shot->description;
  } else if (!scene.text.empty()) {
    // Take first 200 chars of scene text if too long
    std::string sceneText = scene.text;
    if (sceneText.length() > 200) {
      sceneText = sceneText.substr(0, 197) + "...";
    }
    prompt << sceneText;
  }

  // Add characters with more context
  std::vector<std::string> characters = shot ? shot->characters : scene.characters;
  if (!characters.empty()) {
    if (characters.size() == 1) {
      prompt << ", featuring " << characters[0];
    } else if (characters.size() == 2) {
      prompt << ", featuring " << characters[0] << " and " << characters[1];
    } else {
      prompt << ", featuring " << characters[0] << ", " << characters[1];
      if (characters.size() > 2) {
        prompt << " and others";
      }
    }
  }

  // Add location
  std::vector<std::string> locations = shot ? shot->locations : scene.locations;
  if (!locations.empty() && !locations[0].empty()) {
    prompt << ", set in " << locations[0];
  }

  // Add camera angle for shots
  if (shot && !shot->camera.empty()) {
    prompt << ", " << shot->camera << " angle";
  }

  // Add action
  if (shot && !shot->action.empty()) {
    prompt << ", " << shot->action;
  }

  // Add cinematic keywords for tone
  std::string tone = shot ? shot->tone : scene.tone;
  std::string toneKeywords = getToneKeywords(tone);
  if (!toneKeywords.empty()) {
    prompt << ", " << toneKeywords;
  }

  // Add time of day with cinematic lighting
  std::string timeOfDay = shot ? shot->time_of_day : scene.time_of_day;
  std::string timeKeywords = getTimeKeywords(timeOfDay);
  if (!timeKeywords.empty()) {
    prompt << ", " << timeKeywords;
  }

  // Add cinematic quality keywords
  prompt << ", cinematic composition, professional storyboard, detailed illustration";

  return prompt.str();
}

static std::string qualityToStyle(int quality) {
  // Map quality levels to ML-service styles
  switch (quality) {
    case static_cast<int>(wink::v1::QUALITY_BAD):
      return "manga_halftone";
    case static_cast<int>(wink::v1::QUALITY_OK):
      return "doc_handheld";
    case static_cast<int>(wink::v1::QUALITY_GREAT):
      return "";  // use scene visual_style
    default:
      return "doc_handheld";
  }
}

static std::string qualityProfileIdForLevel(wink::v1::QualityLevel quality) {
  switch (quality) {
    case wink::v1::QUALITY_BAD:
      return "sketch";
    case wink::v1::QUALITY_GREAT:
      return "final";
    case wink::v1::QUALITY_OK:
    default:
      return "color";
  }
}

static std::vector<unsigned char> base64Decode(const std::string& encoded) {
  static const std::string base64Chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::vector<unsigned char> result;
  std::vector<int> T(256, -1);
  for (int i = 0; i < 64; i++) T[base64Chars[i]] = i;

  int val = 0, valb = -8;
  for (unsigned char c : encoded) {
    if (T[c] == -1)
      break;
    val = (val << 6) + T[c];
    valb += 6;
    if (valb >= 0) {
      result.push_back(char((val >> valb) & 0xFF));
      valb -= 8;
    }
  }
  return result;
}

std::string buildGenerationMetadata(const DbTask& task, const DbScene& scene, wink::v1::QualityLevel quality,
                                    const std::string& style, const std::vector<std::string>& shotIds,
                                    bool regenerate, const std::optional<int>& seed,
                                    const std::optional<double>& guidance,
                                    const std::string& negativePrompt) {
  std::ostringstream out;
  out << "{";
  out << "\"task_id\":\"" << utils::json_escape(task.id) << "\",";
  out << "\"scene_id\":\"" << utils::json_escape(scene.id) << "\",";
  out << "\"scene_title\":\"" << utils::json_escape(scene.title) << "\",";
  out << "\"quality\":\"" << fidelityFromQuality(quality) << "\",";
  out << "\"tone\":\"" << utils::json_escape(scene.tone) << "\",";
  out << "\"visual_style\":\"" << utils::json_escape(scene.visual_style) << "\",";
  out << "\"time_of_day\":\"" << utils::json_escape(scene.time_of_day) << "\",";
  if (!style.empty()) {
    out << "\"style\":\"" << utils::json_escape(style) << "\",";
  }
  out << "\"selected_shots\":" << shotIds.size() << ",";
  if (!shotIds.empty()) {
    out << "\"shot_ids\":[";
    for (std::size_t i = 0; i < shotIds.size(); ++i) {
      if (i)
        out << ",";
      out << "\"" << utils::json_escape(shotIds[i]) << "\"";
    }
    out << "],";
  }
  if (seed.has_value()) {
    out << "\"seed\":" << *seed << ",";
  }
  if (guidance.has_value()) {
    out << "\"guidance\":" << *guidance << ",";
  }
  if (!negativePrompt.empty()) {
    out << "\"negative_prompt\":\"" << utils::json_escape(negativePrompt) << "\",";
  }
  out << "\"regenerate_existing\":" << (regenerate ? "true" : "false") << ",";
  appendStringArray(out, "characters", scene.characters);
  out << ",";
  appendStringArray(out, "locations", scene.locations);
  out << ",";
  appendStringArray(out, "props", scene.props);
  out << ",";
  const std::string excerpt = scene.text.size() > 600 ? scene.text.substr(0, 600) : scene.text;
  out << "\"scene_excerpt\":\"" << utils::json_escape(excerpt) << "\"";
  out << "}";
  return out.str();
}

template <typename Fn>
void appendField(std::ostringstream& out, bool& first, Fn&& writer) {
  if (!first)
    out << ",";
  writer();
  first = false;
}

void appendRepeatedStringArray(std::ostringstream& out, const char* key,
                               const google::protobuf::RepeatedPtrField<std::string>& values) {
  out << "\"" << key << "\":[";
  for (int i = 0; i < values.size(); ++i) {
    if (i)
      out << ",";
    out << "\"" << utils::json_escape(values.Get(i)) << "\"";
  }
  out << "]";
}

std::string buildEditJobPayload(const wink::v1::EditFrameRequest& in) {
  std::ostringstream out;
  out << "{";
  bool first = true;
  appendField(out, first, [&] { out << "\"generation_id\":\"" << utils::json_escape(in.generation_id()) << "\""; });
  appendField(out, first, [&] { out << "\"prompt\":\"" << utils::json_escape(in.prompt()) << "\""; });
  if (!in.frame_id().empty()) {
    appendField(out, first, [&] { out << "\"frame_id\":\"" << utils::json_escape(in.frame_id()) << "\""; });
  }
  if (!in.negative_prompt().empty()) {
    appendField(out, first,
                [&] { out << "\"negative_prompt\":\"" << utils::json_escape(in.negative_prompt()) << "\""; });
  }
  if (in.seed() != 0) {
    appendField(out, first, [&] { out << "\"seed\":" << in.seed(); });
  }
  if (in.add_objects_size() > 0) {
    appendField(out, first, [&] { appendRepeatedStringArray(out, "add_objects", in.add_objects()); });
  }
  if (in.remove_objects_size() > 0) {
    appendField(out, first, [&] { appendRepeatedStringArray(out, "remove_objects", in.remove_objects()); });
  }
  if (!in.author().empty()) {
    appendField(out, first, [&] { out << "\"author\":\"" << utils::json_escape(in.author()) << "\""; });
  }
  out << "}";
  return out.str();
}

std::string buildAnimateJobPayload(const wink::v1::AnimateFrameRequest& in) {
  std::ostringstream out;
  out << "{";
  bool first = true;
  appendField(out, first, [&] { out << "\"generation_id\":\"" << utils::json_escape(in.generation_id()) << "\""; });
  if (!in.prompt().empty()) {
    appendField(out, first, [&] { out << "\"prompt\":\"" << utils::json_escape(in.prompt()) << "\""; });
  }
  if (!in.frame_id().empty()) {
    appendField(out, first, [&] { out << "\"frame_id\":\"" << utils::json_escape(in.frame_id()) << "\""; });
  }
  if (!in.movement().empty()) {
    appendField(out, first, [&] { out << "\"movement\":\"" << utils::json_escape(in.movement()) << "\""; });
  }
  if (!in.duration().empty()) {
    appendField(out, first, [&] { out << "\"duration\":\"" << utils::json_escape(in.duration()) << "\""; });
  }
  if (!in.format().empty()) {
    appendField(out, first, [&] { out << "\"format\":\"" << utils::json_escape(in.format()) << "\""; });
  }
  if (!in.author().empty()) {
    appendField(out, first, [&] { out << "\"author\":\"" << utils::json_escape(in.author()) << "\""; });
  }
  out << "}";
  return out.str();
}

}  // namespace

}  // namespace task_service
