#pragma once
#include <atomic>
#include <string>

namespace metrics {

struct Counters {
  std::atomic<uint64_t> jobsEnqueued{0};
  std::atomic<uint64_t> jobsClaimed{0};
  std::atomic<uint64_t> jobsCompleted{0};
  std::atomic<uint64_t> jobsFailed{0};
  std::atomic<uint64_t> deadlineMiss{0};
  std::atomic<uint64_t> slaBreaches{0};
  std::atomic<uint64_t> durationNsSum{0};
  std::atomic<uint64_t> durationCount{0};
  std::atomic<int64_t>  queueDepth{0};
  std::atomic<int64_t>  inflight{0};
};

Counters& data();

void recordJobEnqueued();
void recordJobClaimed();
void recordJobFinished(bool success, uint64_t durationNs, bool deadlineMiss, bool slaBreached);
void setQueueDepth(int64_t depth);

void        startServer(int port);
void        shutdownServer();
std::string renderPrometheus();

}  // namespace metrics
