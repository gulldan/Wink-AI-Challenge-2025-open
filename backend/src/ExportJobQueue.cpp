#include "ExportJobQueue.h"

#include <utility>
#include <vector>

#include "AppConfig.h"
#include "Logger.h"
#include "RedisClient.h"

bool enqueueExportJob(const ExportJobPayload& payload) {
  try {
    auto&                                            redis  = redis_client::instance();
    const auto&                                      cfg    = config::get().redis;
    std::vector<std::pair<std::string, std::string>> fields = {{"job_id", payload.jobId}};
    redis.xadd(cfg.exportStream, "*", fields.begin(), fields.end());
    return true;
  } catch (const std::exception& ex) {
    LOG_ERROR(std::string("Failed to enqueue export job: ") + ex.what());
    return false;
  }
}
