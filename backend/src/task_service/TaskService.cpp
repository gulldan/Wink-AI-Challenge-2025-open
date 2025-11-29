#include "TaskService.h"

#include <algorithm>
#include <vector>

#include "../../grpc/task_service/TaskServiceCommon.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::tasks {

Status ListTasks(::grpc::ServerContext*, const wink::v1::ListTasksRequest* in,
                 wink::v1::ListTasksReply* out) {
  try {
    const std::size_t requestedLimit = in->limit() ? static_cast<std::size_t>(in->limit()) : 0;
    const std::size_t limit          = std::clamp<std::size_t>(
        requestedLimit == 0 ? kListTasksDefaultLimit : requestedLimit, 1, kListTasksMaxLimit);
    const std::size_t offset     = static_cast<std::size_t>(in->offset());
    const bool        onlyParsed = in->only_parsed();

    LOG_INFO("ListTasks limit=" << limit << " offset=" << offset << " only_parsed=" << onlyParsed);
    auto tasks = db::list_tasks(limit, offset, onlyParsed);
    for (auto& task : tasks) *out->add_tasks() = toProto(task);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListTasks failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListTasks failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status GetTask(::grpc::ServerContext*, const wink::v1::GetTaskRequest* in, wink::v1::Task* out) {
  try {
    LOG_INFO("GetTask task_id=" << in->task_id());
    auto t = db::get_task(in->task_id());
    if (!t || !t->deleted_at.empty()) {
      LOG_WARN("GetTask not found id=" << in->task_id());
      return Status(StatusCode::NOT_FOUND, "task not found");
    }
    *out = toProto(*t);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("GetTask failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("GetTask failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status DeleteTask(::grpc::ServerContext*, const wink::v1::DeleteTaskRequest* in,
                  wink::v1::DeleteTaskReply* out) {
  if (!in || in->task_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "task_id is required");
  }
  auto status = DeleteTaskById(in->task_id());
  if (status.ok() && out)
    out->set_deleted(true);
  return status;
}

Status DeleteTaskById(const std::string& task_id) {
  if (task_id.empty())
    return Status(StatusCode::INVALID_ARGUMENT, "task_id is required");

  auto task = db::get_task(task_id);
  if (!task) {
    LOG_INFO("DeleteTaskById noop, task not found id=" << task_id);
    return Status::OK;
  }

  bool                     alreadyDeleted = !task->deleted_at.empty();
  std::vector<std::string> objectKeys;
  const std::string        docKey = task->source_url.empty() ? std::string{} : taskObjectKey(*task);
  if (!docKey.empty())
    objectKeys.push_back(docKey);

  std::vector<DbGeneration> generations;
  std::vector<DbExportJob>  exportJobs;
  std::vector<DbFrameJob>   frameJobs;
  if (!alreadyDeleted) {
    generations = db::list_generations(task_id);
    exportJobs  = db::list_export_jobs_for_task(task_id);
    frameJobs   = db::list_frame_jobs_for_task(task_id);
    db::delete_task_content(task_id);
    db::mark_task_deleted(task_id);
  }

  for (const auto& g : generations)
    if (!g.storage_key.empty())
      objectKeys.push_back(g.storage_key);
  for (const auto& job : exportJobs)
    if (!job.artifact_storage_key.empty())
      objectKeys.push_back(job.artifact_storage_key);
  for (const auto& job : frameJobs)
    if (!job.artifact_storage_key.empty())
      objectKeys.push_back(job.artifact_storage_key);

  auto        s3           = makeS3();
  const auto& cfg          = config::get();
  bool        storageError = false;
  bool        docDeleted   = false;
  for (const auto& key : objectKeys) {
    if (key.empty())
      continue;
    if (!s3->deleteObject(cfg.minio.bucket, key.c_str())) {
      LOG_WARN("DeleteTaskById: failed to delete object key=" << key);
      storageError = true;
    } else if (key == docKey) {
      docDeleted = true;
    }
  }

  if (docDeleted && !task->source_url.empty()) {
    db::clear_task_source(task_id);
  }

  LOG_INFO("DeleteTaskById completed for task_id=" << task_id);
  if (storageError)
    return Status(StatusCode::INTERNAL, "failed to delete some storage objects");
  return Status::OK;
}

}  // namespace task_service::tasks
