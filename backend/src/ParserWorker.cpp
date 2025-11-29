#include "ParserWorker.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <optional>
#include <sw/redis++/redis++.h>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "AppConfig.h"
#include "Db.h"
#include "Logger.h"
#include "Metrics.h"
#include "ParseJobQueue.h"
#include "ParserWorkflow.h"
#include "RedisClient.h"

namespace {
using RawFieldList = std::vector<std::pair<std::string, std::string>>;
using RawEntry     = std::pair<std::string, RawFieldList>;
using RawStream    = std::pair<std::string, std::vector<RawEntry>>;

std::vector<std::thread> g_threads;
std::atomic<bool>        g_stop{false};
constexpr uint64_t       kSlaDurationNs =
    std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::minutes(5)).count();
constexpr int kJobStatusRunning   = 2;
constexpr int kJobStatusSucceeded = 3;
constexpr int kJobStatusFailed    = 4;

void ensure_group(sw::redis::Redis& redis, const config::Redis& cfg) {
  try {
    redis.xgroup_create(cfg.parseStream, cfg.consumerGroup, "$", true);
    LOG_INFO("Created Redis consumer group " << cfg.consumerGroup << " on stream " << cfg.parseStream);
  } catch (const sw::redis::ReplyError& e) {
    std::string msg = e.what();
    if (msg.find("BUSYGROUP") == std::string::npos) {
      throw;
    }
  }
}

bool build_payload(const RawEntry& entry, ParseJobPayload& out) {
  std::unordered_map<std::string, std::string> map;
  for (const auto& fv : entry.second) {
    map.emplace(fv.first, fv.second);
  }
  auto get = [&map](const char* key) -> std::optional<std::string> {
    auto it = map.find(key);
    if (it == map.end())
      return std::nullopt;
    return it->second;
  };
  auto task   = get("task_id");
  auto bucket = get("bucket");
  auto jobId  = get("job_id");
  auto key    = get("object_key");
  if (!task || !bucket || !key)
    return false;
  out.taskId      = *task;
  out.jobId       = jobId.value_or("");
  out.bucket      = *bucket;
  out.objectKey   = *key;
  out.contentType = get("content_type").value_or("");
  out.createdAtMs = get("created_at_ms").has_value() ? std::stoll(*get("created_at_ms")) : 0;
  out.deadlineMs  = get("deadline_ms").has_value() ? std::stoll(*get("deadline_ms")) : 0;
  out.attempt     = get("attempt").has_value() ? std::stoi(*get("attempt")) : 0;
  return true;
}

void worker_loop(int index) {
  auto&       redis = redis_client::instance();
  const auto& cfg   = config::get().redis;
  ensure_group(redis, cfg);

  const std::string consumerName = "parser-" + std::to_string(index);
  while (!g_stop.load()) {
    try {
      std::vector<std::pair<std::string, std::string>> request{{cfg.parseStream, ">"}};
      std::vector<RawStream>                           streams;
      redis.xreadgroup(cfg.consumerGroup, consumerName, request.begin(), request.end(),
                       std::back_inserter(streams));

      if (streams.empty()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        continue;
      }

      for (auto& stream : streams) {
        for (auto& entry : stream.second) {
          ParseJobPayload payload;
          if (!build_payload(entry, payload)) {
            LOG_ERROR("ParserWorker: malformed payload, acking id=" << entry.first);
            redis.xack(cfg.parseStream, cfg.consumerGroup, entry.first);
            redis.xdel(cfg.parseStream, entry.first);
            continue;
          }

          int64_t now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
          bool deadlineMiss = payload.deadlineMs > 0 && now_ms > payload.deadlineMs;
          metrics::recordJobClaimed();
          auto        start   = std::chrono::steady_clock::now();
          bool        success = false;
          std::string jobError;
          try {
            if (deadlineMiss) {
              LOG_WARN("ParserWorker: skipping expired job task_id=" << payload.taskId);
              jobError = "deadline exceeded";
            } else {
              if (!payload.jobId.empty()) {
                try {
                  db::update_job_status(payload.jobId, kJobStatusRunning, 0, "", "");
                } catch (const std::exception& ex) {
                  LOG_WARN("ParserWorker: failed to mark job running id=" << payload.jobId
                                                                          << " error=" << ex.what());
                }
              }
              success = parser_workflow::Process(payload);
            }
          } catch (const std::exception& ex) {
            LOG_ERROR("ParserWorker: processing failed task_id=" << payload.taskId << " error=" << ex.what());
            jobError = ex.what();
          }
          auto       end         = std::chrono::steady_clock::now();
          auto       duration_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
          auto       duration_ms = std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
          const bool slaBreached = static_cast<uint64_t>(duration_ns) > kSlaDurationNs;
          metrics::recordJobFinished(success, static_cast<uint64_t>(duration_ns), deadlineMiss, slaBreached);

          if (slaBreached) {
            LOG_ERROR("ParserWorker: SLA breach task_id=" << payload.taskId
                                                          << " duration_ms=" << duration_ms);
          }
          LOG_INFO("ParserWorker: job finished task_id=" << payload.taskId << " success=" << success
                                                         << " duration_ms=" << duration_ms
                                                         << " deadline_miss=" << deadlineMiss);
          if (!payload.jobId.empty()) {
            try {
              if (success) {
                db::update_job_status(payload.jobId, kJobStatusSucceeded, 100, "", "");
              } else {
                const std::string errorMessage =
                    jobError.empty() ? (deadlineMiss ? "deadline exceeded" : "parse failed") : jobError;
                db::update_job_status(payload.jobId, kJobStatusFailed, 100, errorMessage, "");
              }
            } catch (const std::exception& ex) {
              LOG_WARN("ParserWorker: failed to update job status id=" << payload.jobId
                                                                       << " error=" << ex.what());
            }
          }

          try {
            redis.xack(cfg.parseStream, cfg.consumerGroup, entry.first);
            redis.xdel(cfg.parseStream, entry.first);
            auto depth = redis.xlen(cfg.parseStream);
            metrics::setQueueDepth(static_cast<int64_t>(depth));
          } catch (const std::exception& ex) {
            LOG_ERROR("ParserWorker: failed to ack/delete entry: " << ex.what());
          }
        }
      }
    } catch (const std::exception& ex) {
      LOG_ERROR("ParserWorker: redis loop error: " << ex.what());
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
  }
}
}  // namespace

namespace parser_worker {

void start() {
  const auto threadCount = config::get().workers.parserThreads;
  if (threadCount <= 0) {
    LOG_WARN("ParserWorker: disabled because PARSER_WORKER_THREADS<=0");
    return;
  }
  redis_client::init();
  g_stop.store(false);
  g_threads.reserve(threadCount);
  for (int i = 0; i < threadCount; ++i) {
    g_threads.emplace_back(worker_loop, i);
  }
  LOG_INFO("ParserWorker: started " << threadCount << " worker thread(s)");
}

void shutdown() {
  g_stop.store(true);
  for (auto& t : g_threads) {
    if (t.joinable())
      t.join();
  }
  g_threads.clear();
  LOG_INFO("ParserWorker: stopped");
}

}  // namespace parser_worker
