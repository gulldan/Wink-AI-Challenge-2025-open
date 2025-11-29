#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>

#include "../../StoryboardService.h"

namespace task_service {

class LlmRequestSemaphore {
 public:
  explicit LlmRequestSemaphore(int maxConcurrent = 2);
  void acquire();
  void release();

 private:
  int                     maxConcurrent_;
  std::atomic<int>        current_;
  std::mutex              mutex_;
  std::condition_variable cv_;
};

class LlmSemaphoreGuard {
 public:
  explicit LlmSemaphoreGuard(LlmRequestSemaphore& sem);
  ~LlmSemaphoreGuard();
  LlmSemaphoreGuard(const LlmSemaphoreGuard&)            = delete;
  LlmSemaphoreGuard& operator=(const LlmSemaphoreGuard&) = delete;

 private:
  LlmRequestSemaphore& sem_;
};

extern LlmRequestSemaphore g_llmSemaphore;

StoryboardService::Config makeStoryboardCfg();

}  // namespace task_service
