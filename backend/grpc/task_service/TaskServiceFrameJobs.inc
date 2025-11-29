::grpc::Status TaskServiceImpl::EditFrame(::grpc::ServerContext* ctx,
                                          const wink::v1::EditFrameRequest* in,
                                          wink::v1::FrameJob* out)
{
  return task_service::frame_jobs::EditFrame(ctx, in, out);
}

::grpc::Status TaskServiceImpl::AnimateFrame(::grpc::ServerContext* ctx,
                                             const wink::v1::AnimateFrameRequest* in,
                                             wink::v1::FrameJob* out)
{
  return task_service::frame_jobs::AnimateFrame(ctx, in, out);
}

::grpc::Status TaskServiceImpl::GetFrameJob(::grpc::ServerContext* ctx,
                                            const wink::v1::GetFrameJobRequest* in,
                                            wink::v1::FrameJob* out)
{
  return task_service::frame_jobs::GetFrameJob(ctx, in, out);
}

::grpc::Status TaskServiceImpl::ListFrameJobs(::grpc::ServerContext* ctx,
                                              const wink::v1::ListFrameJobsRequest* in,
                                              wink::v1::ListFrameJobsReply* out)
{
  return task_service::frame_jobs::ListFrameJobs(ctx, in, out);
}

::grpc::Status TaskServiceImpl::ListFrameJobEvents(::grpc::ServerContext* ctx,
                                                   const wink::v1::ListFrameJobEventsRequest* in,
                                                   wink::v1::ListFrameJobEventsReply* out)
{
  return task_service::frame_jobs::ListFrameJobEvents(ctx, in, out);
}
