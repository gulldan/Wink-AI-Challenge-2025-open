#include <algorithm>
#include <limits>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../../grpc/task_service/TaskServiceCommon.h"
#include "../../MLServiceClient.h"
#include "../GenerationService.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::generation {

Status RequestGeneration(::grpc::ServerContext*, const wink::v1::RequestGenerationRequest* in,
                         wink::v1::Generation* out) {
  std::string currentJobId;
  auto        markJobFailed = [&](const std::string& message) {
    if (currentJobId.empty())
      return;
    try {
      db::update_job_status(currentJobId, kJobStatusFailed, 100, message, "");
      // Create notification for failed job
      auto job = db::get_job(currentJobId);
      if (job) {
        create_notification_for_job(currentJobId, kJobStatusFailed, job->job_type, job->task_id,
                                           job->metadata, message);
      }
    } catch (const std::exception& ex) {
      LOG_WARN("RequestGeneration: failed to update job status id=" << currentJobId
                                                                           << " error=" << ex.what());
    }
  };

  try {
    LOG_INFO("RequestGeneration task_id=" << in->task_id() << " scene_id=" << in->scene_id());
    auto t = db::get_task(in->task_id());
    if (!t)
      return Status(StatusCode::NOT_FOUND, "task not found");

    auto scenes = db::list_scenes(in->task_id());
    if (scenes.empty()) {
      return Status(StatusCode::FAILED_PRECONDITION, "task not parsed yet");
    }

    DbScene* targetScene = nullptr;
    for (auto& s : scenes)
      if (s.id == in->scene_id()) {
        targetScene = &s;
        break;
      }
    if (!targetScene) {
      LOG_WARN("RequestGeneration scene not found task_id=" << in->task_id()
                                                            << " scene_id=" << in->scene_id());
      return Status(StatusCode::NOT_FOUND, "scene not found");
    }

    const auto& cfg = config::get();
    auto        s3  = makeS3();
    s3->ensureBucket(cfg.minio.bucket);

    // Get all shots for this scene
    auto shots = db::list_shots(in->scene_id());
    if (shots.empty()) {
      LOG_WARN("RequestGeneration no shots found for scene_id=" << in->scene_id());
      return Status(StatusCode::FAILED_PRECONDITION, "scene has no shots - run GenerateStoryboard first");
    }

    std::vector<DbShot>      targetShots;
    std::vector<std::string> requestedShotIds(in->shot_ids().begin(), in->shot_ids().end());
    if (!requestedShotIds.empty()) {
      std::unordered_map<std::string, DbShot> shotById;
      shotById.reserve(shots.size());
      for (const auto& shot : shots) {
        shotById.emplace(shot.id, shot);
      }
      targetShots.reserve(requestedShotIds.size());
      for (const auto& id : requestedShotIds) {
        auto it = shotById.find(id);
        if (it != shotById.end()) {
          targetShots.push_back(it->second);
        }
      }
      if (targetShots.empty()) {
        LOG_WARN("RequestGeneration requested shots not found scene_id=" << in->scene_id());
        return Status(StatusCode::NOT_FOUND, "requested shot_ids were not found in scene");
      }
      std::sort(targetShots.begin(), targetShots.end(),
                [](const DbShot& a, const DbShot& b) { return a.index < b.index; });
    } else {
      targetShots = shots;
    }

    const bool regenerateExisting = in->regenerate_existing();

    // Check if there's already an active generation job for this scene with the same quality
    int jobType = jobTypeFromQuality(in->quality());
    if (db::has_active_job_for_scene(in->scene_id(), jobType)) {
      LOG_WARN("RequestGeneration: active job already exists for scene_id=" << in->scene_id()
                                                                            << " job_type=" << jobType);
      return Status(StatusCode::ALREADY_EXISTS, "image generation is already in progress for this scene");
    }

    std::string requestedStyle = in->style();
    if (requestedStyle.empty() && !targetScene->visual_style.empty()) {
      requestedStyle = targetScene->visual_style;
    }

    std::string baseStyle = requestedStyle;
    if (baseStyle.empty()) {
      baseStyle = qualityToStyle((int)in->quality());
    }
    if (baseStyle.empty()) {
      baseStyle = "doc_handheld";  // default fallback
    }

    std::vector<std::string> payloadShotIds;
    payloadShotIds.reserve(targetShots.size());
    for (const auto& shot : targetShots) {
      payloadShotIds.push_back(shot.id);
    }

    // Initialize ML service client
    MLServiceClient::Config mlConfig;
    mlConfig.baseUrl = cfg.mlService.baseUrl.empty() ? "http://ml-service:8000" : cfg.mlService.baseUrl;
    mlConfig.timeoutSeconds = 120;
    MLServiceClient mlClient(mlConfig);

    // Get quality profile
    const std::string               desiredProfileId = qualityProfileIdForLevel(in->quality());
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

    const std::string  negativePrompt    = in->negative_prompt();
    const int64_t      requestedSeed     = in->seed();
    const double       requestedGuidance = in->guidance();
    std::optional<int> metadataSeed;
    if (requestedSeed > 0 && requestedSeed <= std::numeric_limits<int>::max()) {
      metadataSeed = static_cast<int>(requestedSeed);
    }
    double resolvedGuidance = selectedProfile.trueCfgScale;
    if (requestedGuidance > 0.0) {
      resolvedGuidance = requestedGuidance;
    }
    std::optional<double> metadataGuidance;
    if (resolvedGuidance > 0.0) {
      metadataGuidance = resolvedGuidance;
    }

    DbJob jobRecord;
    jobRecord.id       = new_id();
    jobRecord.task_id  = t->id;
    jobRecord.job_type = jobType;
    jobRecord.status   = kJobStatusPending;
    jobRecord.progress = 0;
    jobRecord.metadata =
        buildGenerationMetadata(*t, *targetScene, in->quality(), baseStyle, payloadShotIds,
                                regenerateExisting, metadataSeed, metadataGuidance, negativePrompt);
    auto insertedJob = db::insert_job(jobRecord);
    currentJobId     = insertedJob.id;

    // Create notification for pending status
    create_notification_for_job(currentJobId, kJobStatusPending, jobType, t->id, jobRecord.metadata);

    db::update_job_status(currentJobId, kJobStatusRunning, 5, "", "");

    // Create notification for running status
    create_notification_for_job(currentJobId, kJobStatusRunning, jobType, t->id, jobRecord.metadata);

    ImageJobPayload payload;
    payload.jobId              = currentJobId;
    payload.taskId             = t->id;
    payload.sceneId            = in->scene_id();
    payload.quality            = static_cast<int>(in->quality());
    payload.style              = baseStyle;
    payload.shotIds            = payloadShotIds;
    payload.regenerateExisting = regenerateExisting;
    payload.width              = selectedProfile.width;
    payload.height             = selectedProfile.height;
    payload.numInferenceSteps  = selectedProfile.numInferenceSteps;
    payload.trueCfgScale       = resolvedGuidance;
    payload.negativePrompt     = negativePrompt;
    payload.seed               = metadataSeed ? *metadataSeed : -1;

    if (!enqueueImageJob(payload)) {
      markJobFailed("failed to enqueue image job");
      return Status(StatusCode::INTERNAL, "failed to enqueue image job");
    }

    wink::v1::Generation placeholder;
    placeholder.set_scene_id(in->scene_id());
    placeholder.set_quality(in->quality());
    *out = placeholder;
    LOG_INFO("RequestGeneration queued job_id=" << currentJobId << " shots=" << payloadShotIds.size());
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("RequestGeneration failed: ") + e.what());
    markJobFailed(e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("RequestGeneration failed: unknown error");
    markJobFailed("unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::generation
