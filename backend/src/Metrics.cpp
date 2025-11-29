#include "Metrics.h"

#include <cerrno>
#include <chrono>
#include <cstring>
#include <netinet/in.h>
#include <sstream>
#include <sys/select.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

#include "Logger.h"

namespace metrics {

namespace {
Counters          g_counters;
std::thread       g_serverThread;
std::atomic<bool> g_stop{false};
int               g_listenFd = -1;

void close_socket(int fd) {
  if (fd >= 0) {
    ::shutdown(fd, SHUT_RDWR);
    ::close(fd);
  }
}

std::string renderPrometheus() {
  std::ostringstream oss;
  auto               sum_ns      = g_counters.durationNsSum.load(std::memory_order_relaxed);
  auto               count       = g_counters.durationCount.load(std::memory_order_relaxed);
  double             sum_seconds = static_cast<double>(sum_ns) / 1'000'000'000.0;

  oss << "# HELP parser_jobs_enqueued_total Number of parser jobs enqueued\n";
  oss << "# TYPE parser_jobs_enqueued_total counter\n";
  oss << "parser_jobs_enqueued_total " << g_counters.jobsEnqueued.load() << "\n";

  oss << "# HELP parser_jobs_claimed_total Number of jobs claimed by workers\n";
  oss << "# TYPE parser_jobs_claimed_total counter\n";
  oss << "parser_jobs_claimed_total " << g_counters.jobsClaimed.load() << "\n";

  oss << "# HELP parser_jobs_completed_total Successful parser jobs\n";
  oss << "# TYPE parser_jobs_completed_total counter\n";
  oss << "parser_jobs_completed_total " << g_counters.jobsCompleted.load() << "\n";

  oss << "# HELP parser_jobs_failed_total Failed parser jobs\n";
  oss << "# TYPE parser_jobs_failed_total counter\n";
  oss << "parser_jobs_failed_total " << g_counters.jobsFailed.load() << "\n";

  oss << "# HELP parser_jobs_deadline_miss_total Jobs that missed SLA deadline\n";
  oss << "# TYPE parser_jobs_deadline_miss_total counter\n";
  oss << "parser_jobs_deadline_miss_total " << g_counters.deadlineMiss.load() << "\n";

  oss << "# HELP parser_jobs_sla_breach_total Jobs exceeding SLA processing time\n";
  oss << "# TYPE parser_jobs_sla_breach_total counter\n";
  oss << "parser_jobs_sla_breach_total " << g_counters.slaBreaches.load() << "\n";

  oss << "# HELP parser_job_duration_seconds_sum Total duration spent parsing\n";
  oss << "# TYPE parser_job_duration_seconds_sum counter\n";
  oss << "parser_job_duration_seconds_sum " << sum_seconds << "\n";

  oss << "# HELP parser_job_duration_seconds_count Count of recorded parse durations\n";
  oss << "# TYPE parser_job_duration_seconds_count counter\n";
  oss << "parser_job_duration_seconds_count " << count << "\n";

  oss << "# HELP parser_queue_depth_current Current Redis stream depth\n";
  oss << "# TYPE parser_queue_depth_current gauge\n";
  oss << "parser_queue_depth_current " << g_counters.queueDepth.load() << "\n";

  oss << "# HELP parser_jobs_inflight Number of jobs being processed right now\n";
  oss << "# TYPE parser_jobs_inflight gauge\n";
  oss << "parser_jobs_inflight " << g_counters.inflight.load() << "\n";

  return oss.str();
}

void handle_client(int client_fd) {
  if (client_fd < 0)
    return;
  char buf[512];
  // Drain request (ignore content)
  ::recv(client_fd, buf, sizeof(buf), MSG_DONTWAIT);

  auto               body = renderPrometheus();
  std::ostringstream resp;
  resp << "HTTP/1.1 200 OK\r\n"
       << "Content-Type: text/plain; version=0.0.4\r\n"
       << "Content-Length: " << body.size() << "\r\n"
       << "Connection: close\r\n\r\n"
       << body;
  const auto payload = resp.str();
  ::send(client_fd, payload.data(), payload.size(), 0);
  close_socket(client_fd);
}

void server_loop(int port) {
  g_listenFd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (g_listenFd < 0) {
    LOG_ERROR("metrics server socket() failed: " << std::strerror(errno));
    return;
  }

  int opt = 1;
  ::setsockopt(g_listenFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

  sockaddr_in addr{};
  addr.sin_family      = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_ANY);
  addr.sin_port        = htons(static_cast<uint16_t>(port));
  if (::bind(g_listenFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
    LOG_ERROR("metrics server bind() failed on port " << port << ": " << std::strerror(errno));
    close_socket(g_listenFd);
    g_listenFd = -1;
    return;
  }

  if (::listen(g_listenFd, 16) < 0) {
    LOG_ERROR("metrics server listen() failed: " << std::strerror(errno));
    close_socket(g_listenFd);
    g_listenFd = -1;
    return;
  }

  LOG_INFO("Metrics server listening on 0.0.0.0:" << port);
  while (!g_stop.load()) {
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(g_listenFd, &readfds);
    timeval tv{1, 0};
    int     ready = ::select(g_listenFd + 1, &readfds, nullptr, nullptr, &tv);
    if (ready > 0 && FD_ISSET(g_listenFd, &readfds)) {
      int client = ::accept(g_listenFd, nullptr, nullptr);
      if (client >= 0) {
        handle_client(client);
      }
    }
  }
  close_socket(g_listenFd);
  g_listenFd = -1;
}
}  // namespace

Counters& data() {
  return g_counters;
}

void recordJobEnqueued() {
  g_counters.jobsEnqueued.fetch_add(1, std::memory_order_relaxed);
}

void recordJobClaimed() {
  g_counters.jobsClaimed.fetch_add(1, std::memory_order_relaxed);
  g_counters.inflight.fetch_add(1, std::memory_order_relaxed);
}

void recordJobFinished(bool success, uint64_t durationNs, bool deadlineMiss, bool slaBreached) {
  if (success) {
    g_counters.jobsCompleted.fetch_add(1, std::memory_order_relaxed);
  } else {
    g_counters.jobsFailed.fetch_add(1, std::memory_order_relaxed);
  }
  if (deadlineMiss) {
    g_counters.deadlineMiss.fetch_add(1, std::memory_order_relaxed);
  }
  if (slaBreached) {
    g_counters.slaBreaches.fetch_add(1, std::memory_order_relaxed);
  }
  g_counters.durationNsSum.fetch_add(durationNs, std::memory_order_relaxed);
  g_counters.durationCount.fetch_add(1, std::memory_order_relaxed);
  g_counters.inflight.fetch_sub(1, std::memory_order_relaxed);
}

void setQueueDepth(int64_t depth) {
  g_counters.queueDepth.store(depth, std::memory_order_relaxed);
}

void startServer(int port) {
  if (g_serverThread.joinable())
    return;
  g_stop.store(false);
  g_serverThread = std::thread([port] { server_loop(port); });
}

void shutdownServer() {
  g_stop.store(true);
  if (g_listenFd >= 0) {
    ::shutdown(g_listenFd, SHUT_RDWR);
  }
  if (g_serverThread.joinable()) {
    g_serverThread.join();
  }
}

}  // namespace metrics
