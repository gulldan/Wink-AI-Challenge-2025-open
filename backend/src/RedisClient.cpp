#include "RedisClient.h"

#include <chrono>
#include <memory>
#include <mutex>

#include "AppConfig.h"
#include "Logger.h"

namespace {
std::unique_ptr<sw::redis::Redis> g_client;
std::once_flag                    g_init;
}  // namespace

namespace redis_client {

void init() {
  std::call_once(g_init, [] {
    const auto&                  cfg = config::get().redis;
    sw::redis::ConnectionOptions opts;
    opts.host            = cfg.host;
    opts.port            = cfg.port;
    opts.socket_timeout  = std::chrono::milliseconds(2000);
    opts.connect_timeout = std::chrono::milliseconds(2000);
    opts.keep_alive      = true;
    try {
      g_client = std::make_unique<sw::redis::Redis>(opts);
      LOG_INFO("Connected to Redis host=" << cfg.host << " port=" << cfg.port);
    } catch (const std::exception& ex) {
      LOG_ERROR(std::string("Failed to connect to redis: ") + ex.what());
      throw;
    }
  });
}

sw::redis::Redis& instance() {
  if (!g_client)
    init();
  return *g_client;
}

}  // namespace redis_client
