#include "ImageJobQueue.h"

#include <sstream>
#include <utility>
#include <vector>

#include "AppConfig.h"
#include "Logger.h"
#include "RedisClient.h"

namespace {

std::string joinShotIds(const std::vector<std::string>& ids) {
  if (ids.empty()) {
    return std::string();
  }
  std::ostringstream out;
  for (std::size_t i = 0; i < ids.size(); ++i) {
    if (i)
      out << ",";
    out << ids[i];
  }
  return out.str();
}

}  // namespace

bool enqueueImageJob(const ImageJobPayload& payload) {
  try {
    auto&              redis = redis_client::instance();
    std::ostringstream cfgScale;
    cfgScale << payload.trueCfgScale;
    std::vector<std::pair<std::string, std::string>> fields = {
        {"job_id", payload.jobId},
        {"task_id", payload.taskId},
        {"scene_id", payload.sceneId},
        {"quality", std::to_string(payload.quality)},
        {"style", payload.style},
        {"shot_ids", joinShotIds(payload.shotIds)},
        {"regenerate_existing", payload.regenerateExisting ? "1" : "0"},
        {"width", std::to_string(payload.width)},
        {"height", std::to_string(payload.height)},
        {"num_inference_steps", std::to_string(payload.numInferenceSteps)},
        {"true_cfg_scale", cfgScale.str()},
        {"negative_prompt", payload.negativePrompt},
        {"seed", std::to_string(payload.seed)},
    };
    const auto& cfg = config::get().redis;
    redis.xadd(cfg.imageStream, "*", fields.begin(), fields.end());
    return true;
  } catch (const std::exception& ex) {
    LOG_ERROR(std::string("Failed to enqueue image job: ") + ex.what());
    return false;
  }
}
