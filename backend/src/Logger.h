#pragma once

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>

namespace logging {

enum class Level { TRACE = 0, DEBUG = 1, INFO = 2, WARN = 3, ERROR = 4 };

inline const char* levelName(Level lvl) {
  switch (lvl) {
    case Level::TRACE:
      return "TRACE";
    case Level::DEBUG:
      return "DEBUG";
    case Level::INFO:
      return "INFO";
    case Level::WARN:
      return "WARN";
    case Level::ERROR:
      return "ERROR";
  }
  return "INFO";
}

inline Level parseLevel(const std::string& value) {
  if (value == "trace" || value == "TRACE")
    return Level::TRACE;
  if (value == "debug" || value == "DEBUG")
    return Level::DEBUG;
  if (value == "warn" || value == "WARN")
    return Level::WARN;
  if (value == "error" || value == "ERROR")
    return Level::ERROR;
  return Level::INFO;
}

inline Level threshold() {
  static Level lvl = [] {
    const char* env = std::getenv("LOG_LEVEL");
    if (!env)
      return Level::INFO;
    return parseLevel(env);
  }();
  return lvl;
}

inline bool enabled(Level lvl) {
  return static_cast<int>(lvl) >= static_cast<int>(threshold());
}

inline void write(Level lvl, const char* file, int line, const std::string& msg) {
  if (!enabled(lvl))
    return;
  using namespace std::chrono;
  const auto now = system_clock::now();
  const auto t   = system_clock::to_time_t(now);
  const auto ms  = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
  std::tm    tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char buf[32];
  std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
  std::ostringstream line_info;
  line_info << "[" << buf << "." << std::setw(3) << std::setfill('0') << ms.count() << "]"
            << "[" << levelName(lvl) << "]"
            << "[tid=" << std::this_thread::get_id() << "] " << file << ":" << line << " | " << msg;
  std::cerr << line_info.str() << std::endl;
}

}  // namespace logging

#define LOG_STREAM(level, expr)                                     \
  do {                                                              \
    std::ostringstream _log_stream__;                               \
    _log_stream__ << expr;                                          \
    logging::write(level, __FILE__, __LINE__, _log_stream__.str()); \
  } while (0)

#define LOG_TRACE(expr) LOG_STREAM(logging::Level::TRACE, expr)
#define LOG_DEBUG(expr) LOG_STREAM(logging::Level::DEBUG, expr)
#define LOG_INFO(expr) LOG_STREAM(logging::Level::INFO, expr)
#define LOG_WARN(expr) LOG_STREAM(logging::Level::WARN, expr)
#define LOG_ERROR(expr) LOG_STREAM(logging::Level::ERROR, expr)
