#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

#include "../../../grpc/task_service/TaskServiceCommon.h"
#include "../../MLServiceClient.h"
#include "../FrameJobService.h"

namespace fs = std::filesystem;
using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::frame_jobs {

Status EditFrame(::grpc::ServerContext*, const wink::v1::EditFrameRequest* in, wink::v1::FrameJob* out) {
  if (!in || in->task_id().empty() || in->scene_id().empty() || in->generation_id().empty() ||
      in->prompt().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "task_id, scene_id, generation_id and prompt are required");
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
      LOG_WARN("EditFrame: failed to update job status id=" << currentJobId << " error=" << ex.what());
    }
  };

  try {
    LOG_INFO("EditFrame task_id=" << in->task_id() << " scene_id=" << in->scene_id()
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
    job.job_type        = kFrameJobTypeEdit;
    job.status          = kFrameJobStatusPending;
    job.progress        = 0;
    job.task_id         = in->task_id();
    job.scene_id        = in->scene_id();
    job.generation_id   = in->generation_id();
    job.frame_id        = in->frame_id();
    job.author          = in->author();
    job.request_payload = buildEditJobPayload(*in);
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
    fs::path downloadedImage = baseDir / ("edit-base-" + new_id() + ".png");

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
    // Get quality from generation
    wink::v1::QualityLevel          quality = static_cast<wink::v1::QualityLevel>(generation->quality);
    const std::string               desiredProfileId = qualityProfileIdForLevel(quality);
    auto                            profileBundle    = mlClient.ListProfiles();
    MLServiceClient::QualityProfile selectedProfile;
    if (!profileBundle.qualities.empty()) {
      for (const auto& profile : profileBundle.qualities) {
        if (profile.id == desiredProfileId) {
          selectedProfile = profile;
          break;
        }
      }
      if (selectedProfile.id.empty()) {
        selectedProfile = profileBundle.qualities.front();
      }
    }
    if (selectedProfile.width <= 0) {
      selectedProfile.width = 1024;
    }
    if (selectedProfile.height <= 0) {
      selectedProfile.height = 1024;
    }
    if (selectedProfile.numInferenceSteps <= 0) {
      selectedProfile.numInferenceSteps = 40;
    }
    if (selectedProfile.trueCfgScale <= 0.0) {
      selectedProfile.trueCfgScale = 5.0;
    }

    // Build edit prompt
    std::ostringstream fullPrompt;
    fullPrompt << in->prompt();
    if (in->add_objects_size() > 0) {
      fullPrompt << ". Add: ";
      for (int i = 0; i < in->add_objects_size(); ++i) {
        if (i > 0)
          fullPrompt << ", ";
        fullPrompt << in->add_objects(i);
      }
    }
    if (in->remove_objects_size() > 0) {
      fullPrompt << ". Remove: ";
      for (int i = 0; i < in->remove_objects_size(); ++i) {
        if (i > 0)
          fullPrompt << ", ";
        fullPrompt << in->remove_objects(i);
      }
    }

    // Call ML service Edit
    MLServiceClient::EditRequest mlRequest;
    mlRequest.baseImageData     = baseImageData;
    mlRequest.prompt            = fullPrompt.str();
    mlRequest.negativePrompt    = in->negative_prompt();
    mlRequest.numImages         = 1;
    mlRequest.numInferenceSteps = 20;
    mlRequest.trueCfgScale      = 3.5;
    mlRequest.seed              = in->seed() > 0 ? static_cast<int>(in->seed()) : -1;

    LOG_INFO("EditFrame calling ML service edit job_id=" << jobId << " prompt=\""
                                                         << mlRequest.prompt.substr(0, 80) << "...\"");

    auto mlResult = mlClient.Edit(mlRequest);
    if (!mlResult.success || mlResult.imagesBase64.empty()) {
      const std::string error =
          mlResult.errorMessage.empty() ? "ML service edit failed" : mlResult.errorMessage;
      markJobFailed(error);
      return Status(StatusCode::INTERNAL, error);
    }

    db::update_frame_job_status(jobId, kFrameJobStatusRunning, 70, "", std::nullopt);

    // Decode result image
    std::vector<unsigned char> editedImageData = base64Decode(mlResult.imagesBase64[0]);
    if (editedImageData.empty()) {
      markJobFailed("failed to decode edited image");
      return Status(StatusCode::INTERNAL, "failed to decode edited image");
    }

    // Write to temp file
    fs::path tmpEdited = baseDir / ("edit-result-" + new_id() + ".png");
    {
      std::ofstream f(tmpEdited, std::ios::binary);
      f.write(reinterpret_cast<const char*>(editedImageData.data()), editedImageData.size());
      if (!f.good()) {
        fs::remove(tmpEdited, ec);
        markJobFailed("failed to write edited image");
        return Status(StatusCode::INTERNAL, "failed to write edited image");
      }
    }

    // Upload to MinIO
    const std::string key = "frame-jobs/edit/" + in->scene_id() + "/" + jobId + ".png";
    if (!s3->putObject(cfg.minio.bucket, key.c_str(), tmpEdited.string().c_str(), "image/png")) {
      fs::remove(tmpEdited, ec);
      markJobFailed("s3 put failed");
      return Status(StatusCode::INTERNAL, "s3 put failed");
    }
    fs::remove(tmpEdited, ec);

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
        LOG_INFO("EditFrame updated frame " << in->frame_id() << " with version history");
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
    LOG_INFO("EditFrame completed job_id=" << jobId);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("EditFrame failed: ") + e.what());
    markJobFailed(e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("EditFrame failed: unknown error");
    markJobFailed("unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::frame_jobs
