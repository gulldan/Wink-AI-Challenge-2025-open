::grpc::Status TaskServiceImpl::ListJobs(::grpc::ServerContext* ctx,
                                         const wink::v1::ListJobsRequest* in,
                                         wink::v1::ListJobsReply* out)
{
  return task_service::jobs::ListJobs(ctx, in, out);
}

::grpc::Status TaskServiceImpl::GetJob(::grpc::ServerContext* ctx,
                                       const wink::v1::GetJobRequest* in,
                                       wink::v1::Job* out)
{
  return task_service::jobs::GetJob(ctx, in, out);
}
