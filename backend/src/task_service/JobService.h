#pragma once

#include <grpcpp/grpcpp.h>
#include <wink/v1/task.grpc.pb.h>

namespace task_service::jobs {

::grpc::Status ListJobs(::grpc::ServerContext*, const wink::v1::ListJobsRequest*, wink::v1::ListJobsReply*);
::grpc::Status GetJob(::grpc::ServerContext*, const wink::v1::GetJobRequest*, wink::v1::Job*);

}  // namespace task_service::jobs
