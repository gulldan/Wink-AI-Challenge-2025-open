#include <optional>
#include <string>

#include "../../../grpc/task_service/TaskServiceCommon.h"
#include "../FrameJobService.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::frame_jobs {

Status GetFrameJob(::grpc::ServerContext*, const wink::v1::GetFrameJobRequest* in, wink::v1::FrameJob* out) {
  if (!in || in->job_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "job_id is required");
  }
  try {
    auto job = db::get_frame_job(in->job_id());
    if (!job) {
      return Status(StatusCode::NOT_FOUND, "job not found");
    }
    *out = toProto(*job);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("GetFrameJob failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("GetFrameJob failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status ListFrameJobs(::grpc::ServerContext*, const wink::v1::ListFrameJobsRequest* in,
                     wink::v1::ListFrameJobsReply* out) {
  try {
    std::optional<std::string> taskFilter;
    if (!in->task_id().empty())
      taskFilter = in->task_id();
    std::optional<std::string> sceneFilter;
    if (!in->scene_id().empty())
      sceneFilter = in->scene_id();
    std::optional<std::string> generationFilter;
    if (!in->generation_id().empty())
      generationFilter = in->generation_id();
    std::optional<int> typeFilter;
    if (in->job_type() != wink::v1::FRAME_JOB_TYPE_UNKNOWN)
      typeFilter = static_cast<int>(in->job_type());
    std::optional<int> statusFilter;
    if (in->status() != wink::v1::FRAME_JOB_STATUS_UNKNOWN)
      statusFilter = static_cast<int>(in->status());

    auto jobs = db::list_frame_jobs(in->limit(), in->offset(), taskFilter, sceneFilter, generationFilter,
                                    typeFilter, statusFilter);
    for (auto& job : jobs) *out->add_jobs() = toProto(job);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListFrameJobs failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListFrameJobs failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status ListFrameJobEvents(::grpc::ServerContext*, const wink::v1::ListFrameJobEventsRequest* in,
                          wink::v1::ListFrameJobEventsReply* out) {
  if (!in || in->job_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "job_id is required");
  }
  try {
    if (!db::get_frame_job(in->job_id())) {
      return Status(StatusCode::NOT_FOUND, "job not found");
    }
    auto events = db::list_frame_job_events(in->job_id());
    for (auto& event : events) *out->add_events() = toProto(event);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListFrameJobEvents failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListFrameJobEvents failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::frame_jobs
