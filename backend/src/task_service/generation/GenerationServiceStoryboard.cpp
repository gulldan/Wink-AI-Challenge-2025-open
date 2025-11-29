#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "../../../grpc/task_service/TaskServiceCommon.h"
#include "../../StoryboardService.h"
#include "../../task_service/common/ProtoUtils.h"
#include "../GenerationService.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::generation {

Status GenerateStoryboard(::grpc::ServerContext*, const wink::v1::GenerateStoryboardRequest* in,
                          wink::v1::GenerateStoryboardReply* out) {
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
      LOG_WARN("GenerateStoryboard: failed to update job status id=" << currentJobId
                                                                            << " error=" << ex.what());
    }
  };

  try {
    LOG_INFO("GenerateStoryboard called scene_id="
             << (in ? in->scene_id() : "null")
             << " scene_text_len=" << (in && !in->scene_text().empty() ? in->scene_text().size() : 0)
             << " desired_shots=" << (in ? in->desired_shots() : 0));

    if (!in || (in->scene_text().empty() && in->scene_id().empty())) {
      LOG_WARN("GenerateStoryboard: invalid request - scene_text or scene_id required");
      return Status(StatusCode::INVALID_ARGUMENT, "scene_text or scene_id is required");
    }

    // Helper to create system notification
    auto createSystemNotification = [](const std::string& type, const std::string& title,
                                       const std::string& message, const std::string& task_id = "",
                                       const std::string& scene_id = "") {
      try {
        DbNotification notification;
        notification.id               = new_id();
        notification.user_id          = "";
        notification.type             = type;
        notification.title            = title;
        notification.message          = message;
        notification.related_task_id  = task_id;
        notification.related_scene_id = scene_id;
        db::insert_notification(notification);
        LOG_DEBUG("Created system notification: " << title);
      } catch (const std::exception& e) {
        LOG_WARN("Failed to create system notification: " << e.what());
      }
    };

    std::optional<DbScene> sceneFromDb;
    std::string            sceneId;
    if (!in->scene_id().empty()) {
      sceneId = in->scene_id();
      LOG_INFO("GenerateStoryboard: loading scene from DB scene_id=" << sceneId);
      sceneFromDb = db::get_scene(sceneId);
      if (!sceneFromDb) {
        LOG_WARN("GenerateStoryboard: scene not found scene_id=" << sceneId);
        return Status(StatusCode::NOT_FOUND, "scene not found");
      }
      LOG_INFO("GenerateStoryboard: loaded scene title=" << sceneFromDb->title
                                                         << " text_len=" << sceneFromDb->text.size());

      // Check if there's already an active storyboard generation job for this scene
      if (db::has_active_job_for_scene(sceneId, kJobTypeStoryboard)) {
        LOG_WARN("GenerateStoryboard: active job already exists for scene_id=" << sceneId);
        createSystemNotification("system", "Раскадровка уже генерируется",
                                 "Генерация раскадровки для этой сцены уже выполняется", sceneFromDb->task_id,
                                 sceneId);
        return Status(StatusCode::ALREADY_EXISTS,
                      "storyboard generation is already in progress for this scene");
      }

      // Get task to create job
      auto task = db::get_task(sceneFromDb->task_id);
      if (!task) {
        LOG_WARN("GenerateStoryboard: task not found task_id=" << sceneFromDb->task_id);
        return Status(StatusCode::NOT_FOUND, "task not found");
      }

      // Create job record
      DbJob jobRecord;
      jobRecord.id       = new_id();
      jobRecord.task_id  = task->id;
      jobRecord.job_type = kJobTypeStoryboard;
      jobRecord.status   = kJobStatusPending;
      jobRecord.progress = 0;
      std::ostringstream metadata;
      metadata << "{\"scene_id\":\"" << json_escape(sceneId) << "\"}";
      jobRecord.metadata = metadata.str();
      auto insertedJob   = db::insert_job(jobRecord);
      currentJobId       = insertedJob.id;
      LOG_INFO("GenerateStoryboard: created job id=" << currentJobId << " for scene_id=" << sceneId);

      // Create notification for pending status
      create_notification_for_job(currentJobId, kJobStatusPending, kJobTypeStoryboard, task->id,
                                  jobRecord.metadata);

      db::update_job_status(currentJobId, kJobStatusRunning, 5, "", "");

      // Create notification for running status
      create_notification_for_job(currentJobId, kJobStatusRunning, kJobTypeStoryboard, task->id,
                                  jobRecord.metadata);
    }

    auto cfg = makeStoryboardCfg();
    if (cfg.baseUrl.empty()) {
      LOG_ERROR("GenerateStoryboard: LLM_BASE_URL is not configured");
      std::string errorMsg = "LLM_BASE_URL is not configured";
      markJobFailed(errorMsg);
      if (sceneFromDb) {
        createSystemNotification("system", "Сервис LLM недоступен",
                                 "Сервис LLM не настроен. Попробуйте позже.", sceneFromDb->task_id, sceneId);
      }
      return Status(StatusCode::FAILED_PRECONDITION, errorMsg);
    }

    LOG_INFO("GenerateStoryboard: LLM config baseUrl=" << cfg.baseUrl << " model=" << cfg.model);

    StoryboardService          service(std::move(cfg));
    StoryboardService::Request req;

    std::vector<std::string> inputCharacters(in->characters().begin(), in->characters().end());
    std::vector<std::string> inputLocations(in->locations().begin(), in->locations().end());
    std::vector<std::string> inputProps(in->props().begin(), in->props().end());
    const bool               hasEntityOverrides = !inputCharacters.empty() || !inputLocations.empty() ||
                                    !inputProps.empty() || !in->tone().empty() ||
                                    !in->visual_style().empty() || !in->time_of_day().empty();

    if (in->persist_entities() && !in->scene_id().empty() && hasEntityOverrides) {
      auto updated =
          db::update_scene_entities(in->scene_id(), inputCharacters, inputLocations, inputProps, in->tone(),
                                    in->visual_style(), in->time_of_day(), in->updated_by());
      if (!updated) {
        return Status(StatusCode::NOT_FOUND, "scene not found");
      }
      sceneFromDb     = std::move(updated);
      inputCharacters = sceneFromDb->characters;
      inputLocations  = sceneFromDb->locations;
      inputProps      = sceneFromDb->props;
    }

    req.sceneText = in->scene_text();
    if (req.sceneText.empty() && sceneFromDb) {
      req.sceneText = sceneFromDb->text;
    }
    if (req.sceneText.empty()) {
      return Status(StatusCode::INVALID_ARGUMENT, "scene_text is required");
    }

    req.sceneTitle = in->scene_title();
    if (req.sceneTitle.empty() && sceneFromDb) {
      req.sceneTitle = sceneFromDb->title;
    }

    req.desiredShots = in->desired_shots();
    req.visualTone.assign(in->visual_tone().begin(), in->visual_tone().end());
    req.keyMoments.assign(in->key_moments().begin(), in->key_moments().end());

    if (!inputCharacters.empty()) {
      req.characters = std::move(inputCharacters);
    } else if (sceneFromDb) {
      req.characters = sceneFromDb->characters;
    }

    if (!inputLocations.empty()) {
      req.locations = std::move(inputLocations);
    } else if (sceneFromDb) {
      req.locations = sceneFromDb->locations;
    }

    if (!inputProps.empty()) {
      req.props = std::move(inputProps);
    } else if (sceneFromDb) {
      req.props = sceneFromDb->props;
    }

    if (!in->tone().empty()) {
      req.tone = in->tone();
    } else if (sceneFromDb) {
      req.tone = sceneFromDb->tone;
    }

    if (!in->visual_style().empty()) {
      req.visualStyle = in->visual_style();
    } else if (sceneFromDb) {
      req.visualStyle = sceneFromDb->visual_style;
    }

    if (!in->time_of_day().empty()) {
      req.timeOfDay = in->time_of_day();
    } else if (sceneFromDb) {
      req.timeOfDay = sceneFromDb->time_of_day;
    }

    LOG_INFO("GenerateStoryboard: calling LLM service scene_text_len="
             << req.sceneText.size() << " characters=" << req.characters.size()
             << " locations=" << req.locations.size() << " desired_shots=" << req.desiredShots);

    if (!currentJobId.empty()) {
      db::update_job_status(currentJobId, kJobStatusRunning, 20, "", "");
    }

    // Acquire semaphore slot for LLM request (max 2 concurrent) - RAII guard ensures release
    LlmSemaphoreGuard semGuard(g_llmSemaphore);

    StoryboardService::Result result;
    try {
      result = service.Generate(req);
      LOG_INFO("GenerateStoryboard: LLM returned storyboard_json_count="
               << result.storyboardJson.size() << " raw_response_len=" << result.rawResponse.size());

      if (!result.storyboardJson.empty()) {
        const std::string& firstJson = result.storyboardJson[0];
        LOG_INFO("GenerateStoryboard: first JSON preview (first 500 chars): " << firstJson.substr(
                     0, std::min<size_t>(500, firstJson.size())));
      }

      if (!currentJobId.empty()) {
        db::update_job_status(currentJobId, kJobStatusRunning, 60, "", "");
      }

      for (const auto& item : result.storyboardJson) {
        out->add_storyboard_json(item);
      }
      if (!result.prompt.empty()) {
        out->set_prompt(result.prompt);
      }
      if (!result.rawResponse.empty()) {
        out->set_raw_response(result.rawResponse);
      }
    } catch (const std::exception& e) {
      LOG_ERROR("GenerateStoryboard: LLM service failed: " << e.what());
      std::string errorMsg = e.what();
      markJobFailed(errorMsg);
      // Notification is already created in markJobFailed
      // Also create a system notification if job creation failed
      if (currentJobId.empty() && sceneFromDb) {
        createSystemNotification("system", "Ошибка генерации раскадровки", "Произошла ошибка: " + errorMsg,
                                 sceneFromDb->task_id, sceneId);
      }
      return Status(StatusCode::INTERNAL, errorMsg);
    }

    // Parse and persist shots if scene_id is provided
    if (sceneFromDb && !result.storyboardJson.empty()) {
      try {
        const std::string& jsonStr = result.storyboardJson[0];
        // Simple regex-based extraction for shots array
        // Format:
        // {"scene_ref":{...},"characters":[...],"shots":[{"shot_id":"...","description":"...","camera":"...","action":"...","duration":N,...}]}

        std::vector<DbShot> shots;
        size_t              shotsPos = jsonStr.find("\"shots\":");
        if (shotsPos == std::string::npos) {
          LOG_WARN("GenerateStoryboard: no shots field in JSON response");
          if (!currentJobId.empty()) {
            markJobFailed("no shots field in JSON response");
          }
          return Status(StatusCode::INTERNAL, "no shots field in JSON response");
        }

        size_t arrayStart = jsonStr.find('[', shotsPos);
        if (arrayStart == std::string::npos) {
          LOG_WARN("GenerateStoryboard: shots is not an array");
          if (!currentJobId.empty()) {
            markJobFailed("shots field is not an array");
          }
          return Status(StatusCode::INTERNAL, "shots field is not an array");
        }

        // Extract shots array content
        int    depth    = 0;
        size_t arrayEnd = arrayStart;
        for (size_t i = arrayStart; i < jsonStr.size(); ++i) {
          if (jsonStr[i] == '[')
            depth++;
          else if (jsonStr[i] == ']') {
            depth--;
            if (depth == 0) {
              arrayEnd = i;
              break;
            }
          }
        }

        if (arrayEnd == arrayStart) {
          LOG_WARN("GenerateStoryboard: malformed shots array");
          if (!currentJobId.empty()) {
            markJobFailed("malformed shots array in JSON response");
          }
          return Status(StatusCode::INTERNAL, "malformed shots array");
        }

        std::string shotsArrayStr = jsonStr.substr(arrayStart + 1, arrayEnd - arrayStart - 1);

        // Parse individual shot objects (simplified extraction)
        uint32_t shotIndex = 0;
        size_t   pos       = 0;
        while (pos < shotsArrayStr.size()) {
          size_t objStart = shotsArrayStr.find('{', pos);
          if (objStart == std::string::npos)
            break;

          int    objDepth = 0;
          size_t objEnd   = objStart;
          for (size_t i = objStart; i < shotsArrayStr.size(); ++i) {
            if (shotsArrayStr[i] == '{')
              objDepth++;
            else if (shotsArrayStr[i] == '}') {
              objDepth--;
              if (objDepth == 0) {
                objEnd = i;
                break;
              }
            }
          }

          if (objEnd == objStart)
            break;

          std::string shotStr = shotsArrayStr.substr(objStart, objEnd - objStart + 1);

          DbShot shot;
          shot.id       = new_id();
          shot.scene_id = sceneFromDb->id;
          shot.index    = shotIndex++;

          // Extract string field
          auto extractField = [](const std::string& json, const std::string& field) -> std::string {
            std::string searchKey = "\"" + field + "\":";
            size_t      keyPos    = json.find(searchKey);
            if (keyPos == std::string::npos)
              return "";

            size_t valueStart = json.find('"', keyPos + searchKey.size());
            if (valueStart == std::string::npos)
              return "";
            valueStart++;

            size_t valueEnd = valueStart;
            while (valueEnd < json.size()) {
              if (json[valueEnd] == '"' && (valueEnd == 0 || json[valueEnd - 1] != '\\'))
                break;
              valueEnd++;
            }

            return json.substr(valueStart, valueEnd - valueStart);
          };

          // Extract array field (characters, locations, props)
          auto extractArrayField = [](const std::string& json,
                                      const std::string& field) -> std::vector<std::string> {
            std::vector<std::string> result;
            std::string              searchKey = "\"" + field + "\":";
            size_t                   keyPos    = json.find(searchKey);
            if (keyPos == std::string::npos)
              return result;

            size_t arrayStart = json.find('[', keyPos + searchKey.size());
            if (arrayStart == std::string::npos)
              return result;

            int    depth    = 0;
            size_t arrayEnd = arrayStart;
            for (size_t i = arrayStart; i < json.size(); ++i) {
              if (json[i] == '[')
                depth++;
              else if (json[i] == ']') {
                depth--;
                if (depth == 0) {
                  arrayEnd = i;
                  break;
                }
              }
            }

            if (arrayEnd == arrayStart)
              return result;

            std::string arrayContent = json.substr(arrayStart + 1, arrayEnd - arrayStart - 1);
            size_t      pos          = 0;
            while (pos < arrayContent.size()) {
              // Skip whitespace
              while (pos < arrayContent.size() && std::isspace(arrayContent[pos])) pos++;
              if (pos >= arrayContent.size())
                break;

              // Find string value
              if (arrayContent[pos] == '"') {
                pos++;
                size_t strStart = pos;
                while (pos < arrayContent.size() &&
                       (arrayContent[pos] != '"' || (pos > 0 && arrayContent[pos - 1] == '\\')))
                  pos++;
                if (pos < arrayContent.size()) {
                  result.emplace_back(arrayContent.substr(strStart, pos - strStart));
                  pos++;
                }
              } else {
                pos++;
              }

              // Skip comma
              while (pos < arrayContent.size() &&
                     (std::isspace(arrayContent[pos]) || arrayContent[pos] == ','))
                pos++;
            }

            return result;
          };

          shot.description = extractField(shotStr, "description");
          shot.camera      = extractField(shotStr, "camera");
          shot.action      = extractField(shotStr, "action");

          // Extract duration (number field)
          std::string durationKey = "\"duration\":";
          size_t      durPos      = shotStr.find(durationKey);
          if (durPos != std::string::npos) {
            size_t numStart = durPos + durationKey.size();
            while (numStart < shotStr.size() && std::isspace(shotStr[numStart])) numStart++;
            size_t numEnd = numStart;
            while (numEnd < shotStr.size() && (std::isdigit(shotStr[numEnd]) || shotStr[numEnd] == '.'))
              numEnd++;
            if (numEnd > numStart) {
              shot.shot_duration = std::atoi(shotStr.substr(numStart, numEnd - numStart).c_str());
            }
          }
          if (shot.shot_duration == 0)
            shot.shot_duration = 5;

          // Extract shot-specific entities from LLM response
          std::vector<std::string> llmCharacters  = extractArrayField(shotStr, "characters");
          std::vector<std::string> llmLocations   = extractArrayField(shotStr, "locations");
          std::vector<std::string> llmProps       = extractArrayField(shotStr, "props");
          std::string              llmTone        = extractField(shotStr, "tone");
          std::string              llmVisualStyle = extractField(shotStr, "visual_style");
          std::string              llmTimeOfDay   = extractField(shotStr, "time_of_day");

          LOG_INFO("GenerateStoryboard: LLM returned for shot "
                   << shotIndex << " characters=" << llmCharacters.size() << " locations="
                   << llmLocations.size() << " props=" << llmProps.size() << " tone=" << llmTone
                   << " visual_style=" << llmVisualStyle << " time_of_day=" << llmTimeOfDay);

          // Use LLM values if present, otherwise fallback to scene entities
          shot.characters = llmCharacters.empty() ? sceneFromDb->characters : llmCharacters;
          shot.locations  = llmLocations.empty() ? sceneFromDb->locations : llmLocations;
          shot.props      = llmProps.empty() ? sceneFromDb->props : llmProps;
          shot.tone = llmTone.empty() ? (sceneFromDb->tone.empty() ? "neutral" : sceneFromDb->tone) : llmTone;
          shot.visual_style =
              llmVisualStyle.empty()
                  ? (sceneFromDb->visual_style.empty() ? "storyboard" : sceneFromDb->visual_style)
                  : llmVisualStyle;
          shot.time_of_day = llmTimeOfDay.empty()
                                 ? (sceneFromDb->time_of_day.empty() ? "day" : sceneFromDb->time_of_day)
                                 : llmTimeOfDay;

          shot.notes            = "Generated by LLM via GenerateStoryboard";
          shot.entities_version = sceneFromDb->entities_version;

          LOG_INFO("GenerateStoryboard: final shot "
                   << shotIndex << " description=" << shot.description.substr(0, 50) << " camera="
                   << shot.camera << " action=" << shot.action << " duration=" << shot.shot_duration
                   << " characters=" << shot.characters.size() << " locations=" << shot.locations.size()
                   << " props=" << shot.props.size() << " tone=" << shot.tone
                   << " visual_style=" << shot.visual_style << " time_of_day=" << shot.time_of_day);

          shots.emplace_back(std::move(shot));
          pos = objEnd + 1;
        }

        if (!shots.empty()) {
          LOG_INFO("GenerateStoryboard: inserting " << shots.size() << " shots into DB");
          db::insert_shots(shots);
          LOG_INFO("GenerateStoryboard: persisted " << shots.size() << " shots for scene "
                                                    << sceneFromDb->id);

          if (!currentJobId.empty()) {
            db::update_job_status(currentJobId, kJobStatusSucceeded, 100, "", "");
            // Create notification for successful completion
            auto job = db::get_job(currentJobId);
            if (job) {
              create_notification_for_job(currentJobId, kJobStatusSucceeded, job->job_type, job->task_id,
                                          job->metadata);
            }
            LOG_INFO("GenerateStoryboard: job completed successfully id=" << currentJobId);
          }
        } else {
          LOG_WARN("GenerateStoryboard: no shots extracted from JSON response");
          if (!currentJobId.empty()) {
            markJobFailed("no shots extracted from JSON response");
          }
        }
      } catch (const std::exception& e) {
        LOG_ERROR("GenerateStoryboard: failed to persist shots: " << e.what());
        markJobFailed(e.what());
        // Fail the RPC if shots persistence failed - this is a critical error
        return Status(StatusCode::INTERNAL, std::string("failed to persist shots: ") + e.what());
      }
    } else {
      if (!sceneFromDb) {
        LOG_INFO("GenerateStoryboard: scene_id not provided, skipping shots persistence");
        // Job succeeded even without scene_id (just returning JSON)
        if (!currentJobId.empty()) {
          db::update_job_status(currentJobId, kJobStatusSucceeded, 100, "", "");
          auto job = db::get_job(currentJobId);
          if (job) {
            create_notification_for_job(currentJobId, kJobStatusSucceeded, job->job_type, job->task_id,
                                        job->metadata);
          }
        }
      } else if (result.storyboardJson.empty()) {
        LOG_WARN("GenerateStoryboard: storyboard_json is empty, skipping shots persistence");
        // Empty result is an error when scene_id is provided
        if (!currentJobId.empty()) {
          markJobFailed("storyboard_json is empty");
        }
        return Status(StatusCode::INTERNAL, "storyboard_json is empty");
      } else {
        // scene_id provided but shots persistence was skipped for some reason
        // This shouldn't happen, but mark as succeeded if we have JSON
        if (!currentJobId.empty()) {
          db::update_job_status(currentJobId, kJobStatusSucceeded, 100, "", "");
          auto job = db::get_job(currentJobId);
          if (job) {
            create_notification_for_job(currentJobId, kJobStatusSucceeded, job->job_type, job->task_id,
                                        job->metadata);
          }
        }
      }
    }

    LOG_INFO("GenerateStoryboard: completed successfully");
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("GenerateStoryboard failed: ") + e.what());
    markJobFailed(e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("GenerateStoryboard failed: unknown error");
    markJobFailed("unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::generation
