#include <aws/core/utils/UUID.h>
#include <chrono>
#include <csignal>
#include <filesystem>
#include <grpcpp/ext/proto_server_reflection_plugin.h>
#include <grpcpp/grpcpp.h>
#include <iostream>
#include <memory>
#include <optional>
#include <thread>
#include <vector>
#include <wink/v1/upload.grpc.pb.h>

#include "../grpc/TaskServiceImpl.h"
#include "../grpc/UploadServiceImpl.h"
#include "../minio/MinioS3.h"
#include "AppConfig.h"
#include "AwsRuntime.h"
#include "Db.h"
#include "Logger.h"
#include "Metrics.h"
#include "ParserWorker.h"
#include "RedisClient.h"
#include "TaskStorageUtils.h"

using grpc::Server;
using grpc::ServerBuilder;
namespace fs = std::filesystem;

namespace {
volatile std::sig_atomic_t g_should_stop            = 0;
volatile std::sig_atomic_t g_last_signal            = 0;
constexpr int              kFrameJobStatusPending   = 1;
constexpr int              kFrameJobStatusRunning   = 2;
constexpr int              kFrameJobStatusSucceeded = 3;
constexpr int              kFrameJobStatusFailed    = 4;

std::string new_id() {
  aws_runtime::ensure();
  return Aws::Utils::UUID::RandomUUID();
}

int simulate_frame_jobs() {
  config::loadDotenv();
  db::init();
  const std::vector<int> statuses = {kFrameJobStatusPending, kFrameJobStatusRunning};
  auto                   jobs     = db::list_frame_jobs_by_status(statuses, 50);
  if (jobs.empty()) {
    LOG_INFO("frame-jobs simulate: no pending jobs");
    return 0;
  }
  int processed = 0;
  for (auto& job : jobs) {
    if (job.status == kFrameJobStatusPending) {
      db::update_frame_job_status(job.id, kFrameJobStatusRunning, 25, "", std::nullopt);
      DbFrameJobEvent event;
      event.id       = new_id();
      event.job_id   = job.id;
      event.status   = kFrameJobStatusRunning;
      event.progress = 25;
      event.message  = "simulation: job started";
      db::insert_frame_job_event(event);
    } else if (job.status == kFrameJobStatusRunning) {
      const bool shouldFail = (processed % 4 == 0);
      if (shouldFail) {
        db::update_frame_job_status(job.id, kFrameJobStatusFailed, 100, "simulation: failed", std::nullopt);
        DbFrameJobEvent event;
        event.id       = new_id();
        event.job_id   = job.id;
        event.status   = kFrameJobStatusFailed;
        event.progress = 100;
        event.message  = "simulation: failed";
        db::insert_frame_job_event(event);
      } else {
        db::update_frame_job_status(job.id, kFrameJobStatusSucceeded, 100, "", std::nullopt);
        DbFrameJobEvent event;
        event.id       = new_id();
        event.job_id   = job.id;
        event.status   = kFrameJobStatusSucceeded;
        event.progress = 100;
        event.message  = "simulation: completed";
        db::insert_frame_job_event(event);
      }
    }
    ++processed;
  }
  LOG_INFO("frame-jobs simulate: processed " << processed << " job(s)");
  return 0;
}

int cleanup_uploads() {
  config::loadDotenv();
  db::init();
  const auto& cfg         = config::get();
  const auto  now         = std::chrono::system_clock::now();
  const auto  threshold   = std::chrono::hours(1);
  std::size_t removedDirs = 0;

  if (!cfg.limits.uploadsDir.empty()) {
    std::error_code dir_ec;
    fs::path        base(cfg.limits.uploadsDir);
    if (fs::exists(base, dir_ec)) {
      for (fs::directory_iterator it(base, dir_ec); it != fs::directory_iterator(); it.increment(dir_ec)) {
        if (dir_ec)
          break;
        std::error_code stat_ec;
        if (!it->is_directory(stat_ec) || stat_ec)
          continue;
        auto last_write = fs::last_write_time(it->path(), stat_ec);
        if (stat_ec)
          continue;
#if defined(__cpp_lib_chrono) && __cpp_lib_chrono >= 201907L
        auto sys_time = std::chrono::clock_cast<std::chrono::system_clock>(last_write);
#else
        auto sys_time = now;
#endif
        if (now - sys_time > threshold) {
          std::error_code rm_ec;
          fs::remove_all(it->path(), rm_ec);
          if (!rm_ec)
            ++removedDirs;
        }
      }
    }
  }

  MinioS3Adapter s3(cfg.minio.endpoint, cfg.minio.publicEndpoint, cfg.minio.accessKey, cfg.minio.secretKey,
                    cfg.minio.useSsl);
  auto           staleTasks   = db::list_deleted_tasks_with_storage();
  std::size_t    clearedBlobs = 0;
  for (const auto& task : staleTasks) {
    auto key = taskObjectKey(task);
    if (key.empty())
      continue;
    if (s3.deleteObject(cfg.minio.bucket, key.c_str())) {
      db::clear_task_source(task.id);
      ++clearedBlobs;
    }
  }

  LOG_INFO("uploads cleanup removed " << removedDirs << " stale upload director"
                                      << (removedDirs == 1 ? "y" : "ies") << " and cleared " << clearedBlobs
                                      << " orphaned blob(s)");
  return 0;
}

int cleanup_export_jobs() {
  config::loadDotenv();
  db::init();
  const auto&    cfg = config::get();
  MinioS3Adapter s3(cfg.minio.endpoint, cfg.minio.publicEndpoint, cfg.minio.accessKey, cfg.minio.secretKey,
                    cfg.minio.useSsl);
  auto           expired = db::list_expired_export_jobs(100);
  if (expired.empty()) {
    LOG_INFO("export-jobs cleanup: no expired jobs");
    return 0;
  }
  int cleaned = 0;
  for (auto& job : expired) {
    if (!job.artifact_storage_key.empty()) {
      if (!s3.deleteObject(cfg.minio.bucket, job.artifact_storage_key.c_str())) {
        LOG_WARN("export-jobs cleanup: failed to delete " << job.artifact_storage_key);
      }
    }
    db::mark_export_job_expired(job.id);
    ++cleaned;
  }
  LOG_INFO("export-jobs cleanup: marked " << cleaned << " job(s) as expired");
  return 0;
}

void HandleSignal(int sig) {
  g_last_signal = sig;
  g_should_stop = 1;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc >= 3 && std::string(argv[1]) == "frame-jobs" && std::string(argv[2]) == "simulate") {
    return simulate_frame_jobs();
  }
  if (argc >= 3 && std::string(argv[1]) == "export-jobs" && std::string(argv[2]) == "cleanup") {
    return cleanup_export_jobs();
  }
  if (argc >= 4 && std::string(argv[1]) == "tasks" && std::string(argv[2]) == "delete") {
    config::loadDotenv();
    db::init();
    auto status = TaskServiceImpl::DeleteTaskById(argv[3]);
    if (!status.ok()) {
      LOG_ERROR("Task deletion failed: " << status.error_message());
      return 1;
    }
    LOG_INFO("Deleted task " << argv[3]);
    return 0;
  }
  if (argc >= 3 && std::string(argv[1]) == "uploads" && std::string(argv[2]) == "cleanup") {
    return cleanup_uploads();
  }
  config::loadDotenv();
  db::init();
  redis_client::init();
  const auto&       app  = config::get();
  const std::string addr = "0.0.0.0:" + std::to_string(app.grpcPort);
  LOG_INFO("wink_backend starting on " << addr << " env=" << app.environment);
  metrics::startServer(app.metrics.port);
  parser_worker::start();
  image_job_worker::start();
  export_job_worker::start();

  grpc::reflection::InitProtoReflectionServerBuilderPlugin();
  ServerBuilder builder;
  const auto&   _app_limits       = config::get().limits;
  constexpr int kBytesPerKilobyte = 1024;
  constexpr int kMegabyteInBytes  = kBytesPerKilobyte * kBytesPerKilobyte;
  builder.SetMaxReceiveMessageSize(static_cast<int>(_app_limits.maxChunkSize) + kMegabyteInBytes);
  builder.SetMaxSendMessageSize(static_cast<int>(_app_limits.maxChunkSize) + kMegabyteInBytes);
  auto upload = std::make_unique<UploadServiceImpl>();
  auto task   = std::make_unique<TaskServiceImpl>();

  builder.AddChannelArgument(GRPC_ARG_MAX_RECEIVE_MESSAGE_LENGTH,
                             static_cast<int>(app.limits.maxChunkSize) + kBytesPerKilobyte);

  builder.AddListeningPort(addr, grpc::InsecureServerCredentials());
  builder.RegisterService(upload.get());
  builder.RegisterService(task.get());

  auto server = builder.BuildAndStart();
  if (!server) {
    LOG_ERROR("Failed to start gRPC server on " << addr);
    return 1;
  }
  LOG_INFO("gRPC listening on " << addr);
  std::signal(SIGINT, HandleSignal);
  std::signal(SIGTERM, HandleSignal);

  constexpr int kShutdownCheckIntervalMs = 100;
  std::thread   shutdownThread([server_ptr = server.get(), check_interval = kShutdownCheckIntervalMs] {
    while (!g_should_stop) {
      std::this_thread::sleep_for(std::chrono::milliseconds(check_interval));
    }
    if (g_last_signal != 0) {
      LOG_WARN("Received signal " << g_last_signal << ", shutting down");
    } else {
      LOG_INFO("Shutdown requested, stopping server");
    }
    server_ptr->Shutdown();
  });

  server->Wait();
  g_should_stop = 1;
  shutdownThread.join();
  parser_worker::shutdown();
  image_job_worker::shutdown();
  export_job_worker::shutdown();
  metrics::shutdownServer();
  LOG_INFO("Server stopped gracefully");
  return 0;
}
