#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "../../../grpc/task_service/TaskServiceCommon.h"
#include "../../MLServiceClient.h"
#include "../FrameJobService.h"

namespace fs = std::filesystem;
using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::frame_jobs {

Status AnimateFrame(::grpc::ServerContext*, const wink::v1::AnimateFrameRequest* in,
                    wink::v1::FrameJob* out) {
  if (!in || in->task_id().empty() || in->scene_id().empty() || in->generation_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "task_id, scene_id and generation_id are required");
  }

  std::string currentJobId;
  auto        markJobFailed = [&](const std::string& message) {
    if (currentJobId.empty())
      return;
    try {
      db::update_frame_job_status(currentJobId, kFrameJobStatusFailed, 100, message, std::nullopt);
      DbFrameJobEvent event;
      event.id       = new_id();
      event.job_id   = currentJobId;
      event.status   = kFrameJobStatusFailed;
      event.progress = 100;
      event.message  = message;
      db::insert_frame_job_event(event);
    } catch (const std::exception& ex) {
      LOG_WARN("AnimateFrame: failed to update job status id=" << currentJobId << " error=" << ex.what());
    }
  };

  try {
    LOG_INFO("AnimateFrame task_id=" << in->task_id() << " scene_id=" << in->scene_id()
                                     << " generation_id=" << in->generation_id());
    auto task = db::get_task(in->task_id());
    if (!task) {
      return Status(StatusCode::NOT_FOUND, "task not found");
    }
    bool sceneFound = false;
    auto scenes     = db::list_scenes(in->task_id());
    for (const auto& scene : scenes) {
      if (scene.id == in->scene_id()) {
        sceneFound = true;
        break;
      }
    }
    if (!sceneFound) {
      return Status(StatusCode::NOT_FOUND, "scene not found");
    }

    // Get base generation
    auto generation = db::get_generation(in->generation_id());
    if (!generation) {
      return Status(StatusCode::NOT_FOUND, "generation not found");
    }

    auto        s3  = makeS3();
    const auto& cfg = config::get();
    s3->ensureBucket(cfg.minio.bucket);

    // Create job record
    const std::string jobId = new_id();
    currentJobId            = jobId;

    DbFrameJob job;
    job.id              = jobId;
    job.job_type        = kFrameJobTypeAnimate;
    job.status          = kFrameJobStatusPending;
    job.progress        = 0;
    job.task_id         = in->task_id();
    job.scene_id        = in->scene_id();
    job.generation_id   = in->generation_id();
    job.frame_id        = in->frame_id();
    job.author          = in->author();
    job.request_payload = buildAnimateJobPayload(*in);
    auto inserted       = db::insert_frame_job(job);

    DbFrameJobEvent startEvent;
    startEvent.id       = new_id();
    startEvent.job_id   = inserted.id;
    startEvent.status   = kFrameJobStatusPending;
    startEvent.progress = 0;
    startEvent.message  = "queued";
    db::insert_frame_job_event(startEvent);

    // Update to running
    db::update_frame_job_status(jobId, kFrameJobStatusRunning, 10, "", std::nullopt);

    // Download base image from MinIO
    if (generation->storage_key.empty()) {
      markJobFailed("generation has no storage key");
      return Status(StatusCode::INTERNAL, "generation has no storage key");
    }

    std::error_code ec;
    fs::path        baseDir =
        cfg.limits.uploadsDir.empty() ? fs::temp_directory_path() : fs::path(cfg.limits.uploadsDir);
    fs::create_directories(baseDir, ec);
    fs::path downloadedImage = baseDir / ("animate-base-" + new_id() + ".png");

    if (!s3->getObject(cfg.minio.bucket, generation->storage_key.c_str(), downloadedImage.string().c_str())) {
      fs::remove(downloadedImage, ec);
      markJobFailed("failed to download base image from s3");
      return Status(StatusCode::INTERNAL, "failed to download base image");
    }

    db::update_frame_job_status(jobId, kFrameJobStatusRunning, 30, "", std::nullopt);

    // Read base image into memory
    std::ifstream baseImageFile(downloadedImage, std::ios::binary);
    if (!baseImageFile.good()) {
      fs::remove(downloadedImage, ec);
      markJobFailed("failed to read base image file");
      return Status(StatusCode::INTERNAL, "failed to read base image");
    }
    std::vector<unsigned char> baseImageData((std::istreambuf_iterator<char>(baseImageFile)),
                                             std::istreambuf_iterator<char>());
    baseImageFile.close();
    fs::remove(downloadedImage, ec);

    if (baseImageData.empty()) {
      markJobFailed("base image is empty");
      return Status(StatusCode::INTERNAL, "base image is empty");
    }

    // Initialize ML service client
    MLServiceClient::Config mlConfig;
    mlConfig.baseUrl = cfg.mlService.baseUrl.empty() ? "http://ml-service:8000" : cfg.mlService.baseUrl;
    mlConfig.timeoutSeconds = 120;
    MLServiceClient mlClient(mlConfig);

    // Parse movement parameters (simple heuristic)
    int         rotateDeg    = 0;
    int         moveForward  = 0;
    int         verticalTilt = 0;
    std::string movement     = in->movement();
    std::transform(movement.begin(), movement.end(), movement.begin(), ::tolower);

    if (movement.find("left") != std::string::npos)
      rotateDeg = 45;
    else if (movement.find("right") != std::string::npos)
      rotateDeg = -45;

    if (movement.find("close") != std::string::npos || movement.find("zoom") != std::string::npos) {
      moveForward = 10;
    } else if (movement.find("forward") != std::string::npos) {
      moveForward = 3;
    }

    if (movement.find("top") != std::string::npos ||
        movement.find("down") != std::string::npos && movement.find("view") != std::string::npos) {
      verticalTilt = -2;
    } else if (movement.find("low") != std::string::npos || movement.find("angle") != std::string::npos) {
      verticalTilt = 2;
    }

    // Call ML service Angle
    MLServiceClient::AngleRequest mlRequest;
    mlRequest.baseImageData     = baseImageData;
    mlRequest.prompt            = in->prompt();
    mlRequest.rotateDeg         = rotateDeg;
    mlRequest.moveForward       = moveForward;
    mlRequest.verticalTilt      = verticalTilt;
    mlRequest.loraWeight        = 1.0;
    mlRequest.numImages         = 1;
    mlRequest.numInferenceSteps = 20;
    mlRequest.trueCfgScale      = 3.5;
    mlRequest.seed              = -1;

    LOG_INFO("AnimateFrame calling ML service angle job_id="
             << jobId << " movement=" << movement << " rotate=" << rotateDeg << " forward=" << moveForward
             << " tilt=" << verticalTilt);

    auto mlResult = mlClient.Angle(mlRequest);
    if (!mlResult.success || mlResult.imagesBase64.empty()) {
      const std::string error =
          mlResult.errorMessage.empty() ? "ML service angle failed" : mlResult.errorMessage;
      markJobFailed(error);
      return Status(StatusCode::INTERNAL, error);
    }

    db::update_frame_job_status(jobId, kFrameJobStatusRunning, 70, "", std::nullopt);

    // Decode result image
    std::vector<unsigned char> animatedImageData = base64Decode(mlResult.imagesBase64[0]);
    if (animatedImageData.empty()) {
      markJobFailed("failed to decode animated image");
      return Status(StatusCode::INTERNAL, "failed to decode animated image");
    }

    // Write to temp file
    fs::path tmpAnimated = baseDir / ("animate-result-" + new_id() + ".png");
    {
      std::ofstream f(tmpAnimated, std::ios::binary);
      f.write(reinterpret_cast<const char*>(animatedImageData.data()), animatedImageData.size());
      if (!f.good()) {
        fs::remove(tmpAnimated, ec);
        markJobFailed("failed to write animated image");
        return Status(StatusCode::INTERNAL, "failed to write animated image");
      }
    }

    // Upload to MinIO
    const std::string key = "frame-jobs/animate/" + in->scene_id() + "/" + jobId + ".png";
    if (!s3->putObject(cfg.minio.bucket, key.c_str(), tmpAnimated.string().c_str(), "image/png")) {
      fs::remove(tmpAnimated, ec);
      markJobFailed("s3 put failed");
      return Status(StatusCode::INTERNAL, "s3 put failed");
    }
    fs::remove(tmpAnimated, ec);

    std::string assetUrl = s3->presignGetUrl(cfg.minio.bucket, key, 3600);

    // Update job with success
    db::update_frame_job_status(jobId, kFrameJobStatusSucceeded, 100, "", assetUrl);
    inserted.status               = kFrameJobStatusSucceeded;
    inserted.progress             = 100;
    inserted.result_url           = assetUrl;
    inserted.artifact_storage_key = key;

    // Update frame to track version history
    if (!in->frame_id().empty()) {
      auto existingFrame = db::get_frame(in->frame_id());
      if (existingFrame) {
        DbFrame updatedFrame            = *existingFrame;
        updatedFrame.previous_image_url = existingFrame->image_url;  // Save current as previous
        updatedFrame.image_url          = assetUrl;                  // Set new as current
        updatedFrame.author             = in->author();
        db::update_frame_meta(in->frame_id(), updatedFrame);
        LOG_INFO("AnimateFrame updated frame " << in->frame_id() << " with version history");
      }
    }

    DbFrameJobEvent completeEvent;
    completeEvent.id       = new_id();
    completeEvent.job_id   = jobId;
    completeEvent.status   = kFrameJobStatusSucceeded;
    completeEvent.progress = 100;
    completeEvent.message  = "completed";
    db::insert_frame_job_event(completeEvent);

    *out = toProto(inserted);
    LOG_INFO("AnimateFrame completed job_id=" << jobId);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("AnimateFrame failed: ") + e.what());
    markJobFailed(e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("AnimateFrame failed: unknown error");
    markJobFailed("unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::frame_jobs
