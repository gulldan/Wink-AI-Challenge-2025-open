#include "ExportService.h"

#include <filesystem>
#include <fstream>
#include <sstream>

#include "../../grpc/task_service/TaskServiceCommon.h"

namespace fs = std::filesystem;
using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::exports {
namespace {

wink::v1::ExportFormat normalizeFormat(wink::v1::ExportFormat format) {
  return format == wink::v1::EXPORT_FORMAT_UNKNOWN ? wink::v1::EXPORT_FORMAT_PDF : format;
}

wink::v1::ExportScope normalizeScope(wink::v1::ExportScope                   scope,
                                     const wink::v1::CreateExportJobRequest& in) {
  if (scope != wink::v1::EXPORT_SCOPE_UNKNOWN)
    return scope;
  return in.scene_id().empty() ? wink::v1::EXPORT_SCOPE_TASK : wink::v1::EXPORT_SCOPE_SCENE;
}

MinioS3Adapter* ensureS3(std::unique_ptr<MinioS3Adapter>& out) {
  if (!out)
    out = makeS3();
  return out.get();
}

}  // namespace

Status CreateExportJob(const wink::v1::CreateExportJobRequest* in, wink::v1::ExportJob* out) {
  if (!in || in->task_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "task_id is required");
  }
  auto format = normalizeFormat(in->format());
  auto scope  = normalizeScope(in->scope(), *in);
  if (scope == wink::v1::EXPORT_SCOPE_SCENE && in->scene_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "scene_id is required for scene scope");
  }
  if (scope == wink::v1::EXPORT_SCOPE_SELECTED_FRAMES && in->frame_ids_size() == 0) {
    return Status(StatusCode::INVALID_ARGUMENT, "frame_ids are required for selected frames scope");
  }

  try {
    auto task = db::get_task(in->task_id());
    if (!task) {
      return Status(StatusCode::NOT_FOUND, "task not found");
    }

    const auto& cfg = config::get();
    if (cfg.limits.maxActiveExports > 0) {
      int active = db::count_active_export_jobs();
      if (active >= static_cast<int>(cfg.limits.maxActiveExports)) {
        return Status(StatusCode::RESOURCE_EXHAUSTED, "too many active exports");
      }
    }

    DbExportJob job;
    job.id       = new_id();
    job.task_id  = in->task_id();
    job.scene_id = in->scene_id();
    job.frame_ids.assign(in->frame_ids().begin(), in->frame_ids().end());
    job.format      = static_cast<int>(format);
    job.scope       = static_cast<int>(scope);
    job.quality     = static_cast<int>(in->quality());
    job.status      = kExportJobStatusPending;
    job.progress    = 0;
    job.ttl_seconds = cfg.limits.exportTtlSeconds ? static_cast<int>(cfg.limits.exportTtlSeconds) : 3600;

    auto                   inserted = db::insert_export_job(job);
    std::optional<DbScene> exportScene;
    if (!inserted.scene_id.empty())
      exportScene = db::get_scene(inserted.scene_id);
    const std::string metadata = buildExportMetadata(*task, inserted, exportScene ? &*exportScene : nullptr);
    create_notification_for_job(inserted.id, kJobStatusPending, kJobTypeExport, task->id, metadata);

    if (!enqueueExportJob(ExportJobPayload{inserted.id})) {
      auto failed = db::update_export_job_status(inserted.id, kExportJobStatusFailed, 100,
                                                 "failed to enqueue export job");
      create_notification_for_job(inserted.id, kJobStatusFailed, kJobTypeExport, task->id, metadata,
                                  "failed to enqueue export job");
      if (out)
        *out = toProto(failed);
      return Status(StatusCode::INTERNAL, "failed to enqueue export job");
    }

    if (out)
      *out = toProto(inserted);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("CreateExportJob failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("CreateExportJob failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status GetExportJob(const wink::v1::GetExportJobRequest* in, wink::v1::ExportJob* out) {
  if (!in || in->export_job_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "export_job_id is required");
  }
  try {
    auto job = db::get_export_job(in->export_job_id());
    if (!job) {
      return Status(StatusCode::NOT_FOUND, "export job not found");
    }
    if (out)
      *out = toProto(*job);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("GetExportJob failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("GetExportJob failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status ListExportJobs(const wink::v1::ListExportJobsRequest* in, wink::v1::ListExportJobsReply* out) {
  try {
    std::optional<std::string> taskFilter;
    if (in && !in->task_id().empty())
      taskFilter = in->task_id();
    std::optional<std::string> sceneFilter;
    if (in && !in->scene_id().empty())
      sceneFilter = in->scene_id();
    std::optional<int> formatFilter;
    if (in && in->format() != wink::v1::EXPORT_FORMAT_UNKNOWN)
      formatFilter = static_cast<int>(in->format());
    std::optional<int> scopeFilter;
    if (in && in->scope() != wink::v1::EXPORT_SCOPE_UNKNOWN)
      scopeFilter = static_cast<int>(in->scope());
    std::optional<int> statusFilter;
    if (in && in->status() != wink::v1::EXPORT_JOB_STATUS_UNKNOWN)
      statusFilter = static_cast<int>(in->status());

    auto jobs = db::list_export_jobs(in ? in->limit() : 0, in ? in->offset() : 0, taskFilter, sceneFilter,
                                     formatFilter, scopeFilter, statusFilter);
    if (out) {
      for (auto& job : jobs) *out->add_jobs() = toProto(job);
    }
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListExportJobs failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListExportJobs failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status DownloadExport(const wink::v1::DownloadExportRequest* in, wink::v1::DownloadExportReply* out) {
  if (!in || in->export_job_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "export_job_id is required");
  }
  try {
    auto job = db::get_export_job(in->export_job_id());
    if (!job) {
      return Status(StatusCode::NOT_FOUND, "export job not found");
    }

    if (job->status != kExportJobStatusSucceeded) {
      return Status(StatusCode::FAILED_PRECONDITION, "export job not ready");
    }
    if (!out) {
      return Status::OK;
    }

    const auto&                     cfg = config::get();
    std::unique_ptr<MinioS3Adapter> s3  = makeS3();
    if (!s3) {
      return Status(StatusCode::INTERNAL, "storage is not configured");
    }
    std::string url;
    if (!job->artifact_storage_key.empty()) {
      url = s3->presignGetUrl(cfg.minio.bucket, job->artifact_storage_key, 3600);
    } else if (!job->artifact_url.empty()) {
      url = job->artifact_url;
    }
    out->set_download_url(url);
    out->set_expires_in_seconds(3600);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("DownloadExport failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("DownloadExport failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status DownloadFrame(const wink::v1::DownloadFrameRequest* in, wink::v1::DownloadFrameReply* out) {
  if (!in || in->frame_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "frame_id is required");
  }
  try {
    auto frame = db::get_frame(in->frame_id());
    if (!frame) {
      return Status(StatusCode::NOT_FOUND, "frame not found");
    }
    auto generation = frame->generation_id.empty() ? std::optional<DbGeneration>{}
                                                   : db::get_generation(frame->generation_id);
    if (!generation || generation->storage_key.empty()) {
      return Status(StatusCode::FAILED_PRECONDITION, "frame has no storage artifact");
    }
    const auto&                     cfg = config::get();
    std::unique_ptr<MinioS3Adapter> s3  = makeS3();
    if (!s3) {
      return Status(StatusCode::INTERNAL, "storage is not configured");
    }
    if (out) {
      out->set_download_url(s3->presignGetUrl(cfg.minio.bucket, generation->storage_key, 3600));
      out->set_storage_key(generation->storage_key);
      out->set_expires_in_seconds(3600);
    }
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("DownloadFrame failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("DownloadFrame failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status ExportTask(const wink::v1::ExportTaskRequest* in, wink::v1::ExportTaskReply* out) {
  if (!in || in->task_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "task_id is required");
  }

  try {
    auto task = db::get_task(in->task_id());
    if (!task) {
      return Status(StatusCode::NOT_FOUND, "task not found");
    }

    auto format =
        in->format() == wink::v1::EXPORT_FORMAT_UNKNOWN ? wink::v1::EXPORT_FORMAT_PDF : in->format();
    const uint32_t frameLimit =
        config::get().limits.maxExportFrames ? config::get().limits.maxExportFrames : 200u;

    SceneCache sceneCache;
    auto       allScenes = db::list_scenes(in->task_id());
    sceneCache.seed(allScenes);
    auto generationMap = buildGenerationMap(*task);

    ExportSelection selection;
    selection.frame_ids.assign(in->frame_ids().begin(), in->frame_ids().end());
    selection.scene_id           = in->scene_id();
    selection.include_all_scenes = selection.frame_ids.empty() && selection.scene_id.empty();
    selection.max_frames         = in->max_frames();

    std::unique_ptr<MinioS3Adapter> s3;
    auto                            adapter = ensureS3(s3);
    if (!adapter) {
      return Status(StatusCode::INTERNAL, "storage is not configured");
    }
    const auto&       cfg    = config::get();
    const std::string bucket = cfg.minio.bucket;

    ExportArtifact artifact;
    std::string    buildError;
    if (!buildExportArtifact(*task, sceneCache, generationMap, selection, format, frameLimit, adapter, bucket,
                             artifact, buildError)) {
      LOG_WARN("ExportTask failed to build artifact task_id=" << task->id << " error=" << buildError);
      return Status(StatusCode::FAILED_PRECONDITION, buildError);
    }

    if (artifact.data.size() > cfg.limits.maxUploadSize) {
      return Status(StatusCode::RESOURCE_EXHAUSTED, "export is too large");
    }

    std::error_code ec;
    fs::path        baseDir =
        cfg.limits.uploadsDir.empty() ? fs::temp_directory_path() : fs::path(cfg.limits.uploadsDir);
    fs::create_directories(baseDir, ec);
    fs::path tmp = baseDir / ("export-" + in->task_id() + "-" + new_id() + artifact.extension);
    {
      std::ofstream o(tmp, std::ios::binary);
      o.write(artifact.data.data(), static_cast<std::streamsize>(artifact.data.size()));
    }

    adapter->ensureBucket(bucket);
    std::string key = "exports/" + in->task_id() + "/adhoc/" + new_id() + artifact.extension;
    if (!adapter->putObject(bucket, key.c_str(), tmp.string().c_str(), artifact.contentType)) {
      fs::remove(tmp, ec);
      return Status(StatusCode::INTERNAL, "failed to upload export");
    }
    fs::remove(tmp, ec);
    if (out) {
      auto url = adapter->presignGetUrl(bucket, key, 3600);
      out->set_artifact_url(url);
      out->set_artifact_key(key);
      out->set_expires_in_seconds(3600);
      out->set_frame_count(static_cast<uint32_t>(artifact.frames.size()));
    }
    LOG_INFO("ExportTask stored artifact key=" << key << " frames=" << artifact.frames.size());
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ExportTask failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ExportTask failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::exports
