#include "ParseJobQueue.h"

#include <exception>           // for exception
#include <sw/redis++/redis.h>  // for Redis
#include <utility>
#include <vector>

#include "AppConfig.h"
#include "Logger.h"
#include "Metrics.h"
#include "RedisClient.h"

bool enqueueParseJob(const ParseJobPayload& payload) {
  try {
    auto&                                            redis  = redis_client::instance();
    std::vector<std::pair<std::string, std::string>> fields = {
        {"task_id", payload.taskId},
        {"job_id", payload.jobId},
        {"bucket", payload.bucket},
        {"object_key", payload.objectKey},
        {"content_type", payload.contentType},
        {"created_at_ms", std::to_string(payload.createdAtMs)},
        {"deadline_ms", std::to_string(payload.deadlineMs)},
        {"attempt", std::to_string(payload.attempt)}};
    const auto& cfg = config::get().redis;
    redis.xadd(cfg.parseStream, "*", fields.begin(), fields.end());
    metrics::recordJobEnqueued();
    return true;
  } catch (const std::exception& ex) {
    LOG_ERROR(std::string("Failed to enqueue parse job: ") + ex.what());
    return false;
  }
}
