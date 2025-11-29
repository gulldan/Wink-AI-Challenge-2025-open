#include "SceneService.h"

#include <algorithm>
#include <optional>
#include <sstream>
#include <unordered_map>
#include <vector>

#include "../../grpc/task_service/TaskServiceCommon.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::scenes {

Status ListScenes(::grpc::ServerContext*, const wink::v1::ListScenesRequest* in,
                  wink::v1::ListScenesReply* out) {
  try {
    LOG_INFO("ListScenes task_id=" << in->task_id());
    auto task = db::get_task(in->task_id());
    if (!task || !task->deleted_at.empty())
      return Status(StatusCode::NOT_FOUND, "task not found");
    auto v = db::list_scenes(in->task_id());
    for (auto& s : v) *out->add_scenes() = toProto(s);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListScenes failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListScenes failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status SelectScene(::grpc::ServerContext*, const wink::v1::SelectSceneRequest* in, wink::v1::Task* out) {
  try {
    LOG_INFO("SelectScene task_id=" << in->task_id() << " scene_id=" << in->scene_id());
    auto existing = db::get_task(in->task_id());
    if (!existing || !existing->deleted_at.empty())
      return Status(StatusCode::NOT_FOUND, "task not found");
    db::set_selected_scene(in->task_id(), in->scene_id());
    auto t = db::get_task(in->task_id());
    if (!t || !t->deleted_at.empty())
      return Status(StatusCode::NOT_FOUND, "task not found");
    *out = toProto(*t);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("SelectScene failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("SelectScene failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status RateQuality(::grpc::ServerContext*, const wink::v1::RateQualityRequest* in, wink::v1::Scene* out) {
  try {
    LOG_INFO("RateQuality task_id=" << in->task_id() << " scene_id=" << in->scene_id()
                                    << " quality=" << in->quality());
    auto task = db::get_task(in->task_id());
    if (!task || !task->deleted_at.empty())
      return Status(StatusCode::NOT_FOUND, "task not found");
    auto s = db::set_scene_quality(in->task_id(), in->scene_id(), (int)in->quality());
    if (!s)
      return Status(StatusCode::NOT_FOUND, "scene not found");
    *out = toProto(*s);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("RateQuality failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("RateQuality failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status UpdateSceneEntities(::grpc::ServerContext*, const wink::v1::UpdateSceneEntitiesRequest* in,
                           wink::v1::Scene* out) {
  if (!in || in->scene_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "scene_id is required");
  }
  try {
    std::vector<std::string> characters(in->characters().begin(), in->characters().end());
    std::vector<std::string> locations(in->locations().begin(), in->locations().end());
    std::vector<std::string> props(in->props().begin(), in->props().end());
    auto updated = db::update_scene_entities(in->scene_id(), characters, locations, props, in->tone(),
                                             in->visual_style(), in->time_of_day(), in->updated_by());
    if (!updated) {
      return Status(StatusCode::NOT_FOUND, "scene not found");
    }
    *out = toProto(*updated);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("UpdateSceneEntities failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("UpdateSceneEntities failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status BatchUpdateShots(::grpc::ServerContext*, const wink::v1::BatchUpdateShotsRequest* in,
                        wink::v1::BatchUpdateShotsReply* out) {
  if (!in || in->updates().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "updates list is empty");
  }
  try {
    std::vector<ShotEntitiesUpdate> patches;
    patches.reserve(in->updates_size());
    const std::string defaultActor = in->updated_by().empty() ? std::string("system") : in->updated_by();
    for (const auto& patch : in->updates()) {
      if (patch.shot_id().empty()) {
        return Status(StatusCode::INVALID_ARGUMENT, "shot_id is required for each update");
      }
      ShotEntitiesUpdate upd;
      upd.shot_id = patch.shot_id();
      upd.characters.assign(patch.characters().begin(), patch.characters().end());
      upd.locations.assign(patch.locations().begin(), patch.locations().end());
      upd.props.assign(patch.props().begin(), patch.props().end());
      upd.tone          = patch.tone();
      upd.visual_style  = patch.visual_style();
      upd.time_of_day   = patch.time_of_day();
      upd.shot_duration = patch.shot_duration();
      upd.updated_by    = patch.updated_by().empty() ? defaultActor : patch.updated_by();
      patches.emplace_back(std::move(upd));
    }
    auto result = db::update_shot_entities(patches, defaultActor);
    for (auto& shot : result.updated) {
      *out->add_shots() = toProto(shot);
    }
    for (auto& missing : result.missing) {
      out->add_missing_shot_ids(missing);
    }
    if (result.updated.empty() && result.missing.empty()) {
      return Status(StatusCode::NOT_FOUND, "no shots updated");
    }
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("BatchUpdateShots failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("BatchUpdateShots failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status CreateShot(::grpc::ServerContext*, const wink::v1::CreateShotRequest* in, wink::v1::Shot* out) {
  if (!in || in->scene_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "scene_id is required");
  }
  if (in->shot().description().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "shot description is required");
  }
  try {
    auto scene = db::get_scene(in->scene_id());
    if (!scene) {
      return Status(StatusCode::NOT_FOUND, "scene not found");
    }
    std::optional<std::string> afterId;
    if (!in->after_shot_id().empty()) {
      auto refShot = db::get_shot(in->after_shot_id());
      if (!refShot) {
        return Status(StatusCode::NOT_FOUND, "after_shot_id not found");
      }
      if (refShot->scene_id != in->scene_id()) {
        return Status(StatusCode::INVALID_ARGUMENT, "after_shot_id belongs to another scene");
      }
      afterId = in->after_shot_id();
    }

    DbShot shot;
    shot.id               = new_id();
    shot.scene_id         = in->scene_id();
    shot.index            = 0;
    shot.entities_version = 1;
    applyShotScriptInput(in->shot(), shot);

    auto inserted = db::insert_custom_shot(shot, afterId);
    db::insert_shot_audit(inserted, in->author());

    if (in->persist_entities() && hasShotEntityOverrides(in->shot())) {
      auto updatedScene =
          db::update_scene_entities(in->scene_id(), inserted.characters, inserted.locations, inserted.props,
                                    inserted.tone, inserted.visual_style, inserted.time_of_day, in->author());
      if (!updatedScene) {
        return Status(StatusCode::NOT_FOUND, "scene not found");
      }
    }

    *out = toProto(inserted);
    return Status::OK;
  } catch (const std::runtime_error& e) {
    LOG_ERROR(std::string("CreateShot failed: ") + e.what());
    return Status(StatusCode::INVALID_ARGUMENT, e.what());
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("CreateShot failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("CreateShot failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status UpdateShotScript(::grpc::ServerContext*, const wink::v1::UpdateShotScriptRequest* in,
                        wink::v1::Shot* out) {
  if (!in || in->shot_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "shot_id is required");
  }
  try {
    auto existing = db::get_shot(in->shot_id());
    if (!existing) {
      return Status(StatusCode::NOT_FOUND, "shot not found");
    }
    DbShot patch = *existing;
    applyShotScriptInput(in->shot(), patch);
    auto updated = db::update_shot_script(patch);
    if (!updated) {
      return Status(StatusCode::NOT_FOUND, "shot not found");
    }
    db::insert_shot_audit(*updated, in->author());
    *out = toProto(*updated);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("UpdateShotScript failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("UpdateShotScript failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status DeleteShot(::grpc::ServerContext*, const wink::v1::DeleteShotRequest* in,
                  wink::v1::DeleteShotReply* out) {
  if (!in || in->shot_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "shot_id is required");
  }
  try {
    auto existing = db::get_shot(in->shot_id());
    if (!existing) {
      out->set_deleted(false);
      return Status(StatusCode::NOT_FOUND, "shot not found");
    }
    db::insert_shot_audit(*existing, "system");
    const bool deleted = db::delete_shot(in->shot_id());
    out->set_deleted(deleted);
    if (!deleted) {
      return Status(StatusCode::NOT_FOUND, "shot not found");
    }
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("DeleteShot failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("DeleteShot failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status ListSceneAudit(::grpc::ServerContext*, const wink::v1::ListSceneAuditRequest* in,
                      wink::v1::ListSceneAuditReply* out) {
  if (!in || in->scene_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "scene_id is required");
  }
  try {
    auto events = db::list_scene_audit(in->scene_id(), in->limit(), in->offset());
    for (auto& event : events) {
      *out->add_events() = toProto(event);
    }
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListSceneAudit failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListSceneAudit failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status ListShotAudit(::grpc::ServerContext*, const wink::v1::ListShotAuditRequest* in,
                     wink::v1::ListShotAuditReply* out) {
  if (!in || in->shot_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "shot_id is required");
  }
  try {
    auto events = db::list_shot_audit(in->shot_id(), in->limit(), in->offset());
    for (auto& event : events) {
      *out->add_events() = toProto(event);
    }
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListShotAudit failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListShotAudit failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status GetSceneProcessingStatus(::grpc::ServerContext*, const wink::v1::GetSceneProcessingStatusRequest* in,
                                wink::v1::GetSceneProcessingStatusReply* out) {
  try {
    if (!in || in->scene_id().empty()) {
      return Status(StatusCode::INVALID_ARGUMENT, "scene_id is required");
    }

    const std::string& sceneId = in->scene_id();

    // Check for active storyboard generation job
    bool hasStoryboardJob = db::has_active_job_for_scene(sceneId, kJobTypeStoryboard);
    out->set_is_storyboard_generating(hasStoryboardJob);

    // Check for active image generation jobs (any quality level)
    bool hasImageJob = db::has_active_job_for_scene(sceneId, kJobTypeImageSketch) ||
                       db::has_active_job_for_scene(sceneId, kJobTypeImageColor) ||
                       db::has_active_job_for_scene(sceneId, kJobTypeImageFinal);
    out->set_is_image_generating(hasImageJob);

    // Get latest job statuses if jobs exist
    if (hasStoryboardJob) {
      auto jobs = db::list_jobs(10, 0, std::nullopt, kJobTypeStoryboard);
      for (const auto& job : jobs) {
        if (job.metadata.find(sceneId) != std::string::npos &&
            (job.status == kJobStatusPending || job.status == kJobStatusRunning)) {
          out->set_storyboard_job_status(static_cast<wink::v1::JobStatus>(job.status));
          out->set_storyboard_progress(static_cast<uint32_t>(std::clamp(job.progress, 0, 100)));
          break;
        }
      }
    }

    if (hasImageJob) {
      // Check all image job types
      bool foundImageJob = false;
      for (int jobType : {kJobTypeImageSketch, kJobTypeImageColor, kJobTypeImageFinal}) {
        auto jobs = db::list_jobs(10, 0, std::nullopt, jobType);
        for (const auto& job : jobs) {
          if (job.metadata.find(sceneId) != std::string::npos &&
              (job.status == kJobStatusPending || job.status == kJobStatusRunning)) {
            out->set_image_job_status(static_cast<wink::v1::JobStatus>(job.status));
            out->set_image_progress(static_cast<uint32_t>(std::clamp(job.progress, 0, 100)));
            foundImageJob = true;
            break;
          }
        }
        if (foundImageJob)
          break;
      }
    }

    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("GetSceneProcessingStatus failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("GetSceneProcessingStatus failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::scenes
