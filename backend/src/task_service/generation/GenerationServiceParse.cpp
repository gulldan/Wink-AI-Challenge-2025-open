#include <chrono>
#include <string>

#include "../../../grpc/task_service/TaskServiceCommon.h"
#include "../GenerationService.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::generation {

Status ParseDocument(::grpc::ServerContext*, const wink::v1::ParseRequest* in, wink::v1::ParseReply* out) {
  try {
    LOG_INFO("ParseDocument task_id=" << in->task_id());
    auto t = db::get_task(in->task_id());
    if (!t || !t->deleted_at.empty()) {
      LOG_WARN("ParseDocument not found task_id=" << in->task_id());
      return Status(StatusCode::NOT_FOUND, "task not found");
    }

    auto scenes = db::list_scenes(t->id);
    if (!scenes.empty()) {
      auto          refreshedTask = db::get_task(t->id);
      const DbTask& taskForReply  = refreshedTask ? *refreshedTask : *t;
      *out->mutable_task()        = toProto(taskForReply);
      for (auto& s : scenes) {
        *out->add_scenes() = toProto(s);
      }
      out->mutable_task()->set_scene_count(static_cast<uint32_t>(scenes.size()));
      out->set_llm_mock_json(scenesPreviewJson(taskForReply, scenes));
      LOG_INFO("ParseDocument returned cached scenes task_id=" << t->id << " scenes=" << scenes.size());
      return Status::OK;
    }

    DbJob jobRecord;
    jobRecord.id       = new_id();
    jobRecord.task_id  = t->id;
    jobRecord.job_type = kJobTypeParse;
    jobRecord.status   = kJobStatusPending;
    jobRecord.progress = 0;
    db::insert_job(jobRecord);

    ParseJobPayload payload;
    payload.taskId      = t->id;
    payload.jobId       = jobRecord.id;
    payload.bucket      = config::get().minio.bucket;
    payload.objectKey   = taskObjectKey(*t);
    payload.contentType = t->content_type;
    auto now_ms         = std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::system_clock::now().time_since_epoch())
                      .count();
    payload.createdAtMs = now_ms;
    payload.deadlineMs  = now_ms + 300000;  // 5 минут
    payload.attempt     = 1;

    if (!enqueueParseJob(payload)) {
      db::update_job_status(jobRecord.id, kJobStatusFailed, 0, "failed to enqueue", "");
      return Status(StatusCode::INTERNAL, "failed to enqueue parse job");
    }

    db::set_task_status(t->id, static_cast<int>(wink::v1::STATUS_UPLOADED));
    auto  refreshedTask  = db::get_task(t->id);
    auto& taskForReply   = refreshedTask ? *refreshedTask : *t;
    *out->mutable_task() = toProto(taskForReply);
    out->mutable_task()->set_scene_count(static_cast<uint32_t>(scenes.size()));
    out->set_llm_mock_json(R"({"status":"queued"})");
    LOG_INFO("ParseDocument queued job task_id=" << t->id);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ParseDocument failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ParseDocument failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::generation
