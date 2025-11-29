#include "JobService.h"

#include <optional>

#include "../../grpc/task_service/TaskServiceCommon.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::jobs {

Status ListJobs(::grpc::ServerContext*, const wink::v1::ListJobsRequest* in, wink::v1::ListJobsReply* out) {
  try {
    std::optional<std::string> taskFilter;
    if (!in->task_id().empty())
      taskFilter = in->task_id();
    std::optional<int> typeFilter;
    if (in->job_type() != wink::v1::JOB_TYPE_UNKNOWN)
      typeFilter = static_cast<int>(in->job_type());
    auto jobs = db::list_jobs(in->limit(), in->offset(), taskFilter, typeFilter);
    for (auto& job : jobs) {
      *out->add_jobs() = toProto(job);
    }
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListJobs failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListJobs failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status GetJob(::grpc::ServerContext*, const wink::v1::GetJobRequest* in, wink::v1::Job* out) {
  if (!in || in->job_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "job_id is required");
  }
  try {
    auto job = db::get_job(in->job_id());
    if (!job) {
      return Status(StatusCode::NOT_FOUND, "job not found");
    }
    *out = toProto(*job);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("GetJob failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("GetJob failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::jobs
