#pragma once

#include <grpcpp/grpcpp.h>
#include <wink/v1/task.grpc.pb.h>

namespace task_service::frame_jobs {

::grpc::Status EditFrame(::grpc::ServerContext*, const wink::v1::EditFrameRequest*, wink::v1::FrameJob*);
::grpc::Status AnimateFrame(::grpc::ServerContext*, const wink::v1::AnimateFrameRequest*,
                            wink::v1::FrameJob*);
::grpc::Status GetFrameJob(::grpc::ServerContext*, const wink::v1::GetFrameJobRequest*, wink::v1::FrameJob*);
::grpc::Status ListFrameJobs(::grpc::ServerContext*, const wink::v1::ListFrameJobsRequest*,
                             wink::v1::ListFrameJobsReply*);
::grpc::Status ListFrameJobEvents(::grpc::ServerContext*, const wink::v1::ListFrameJobEventsRequest*,
                                  wink::v1::ListFrameJobEventsReply*);

}  // namespace task_service::frame_jobs
