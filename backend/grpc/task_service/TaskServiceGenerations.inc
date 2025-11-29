::grpc::Status TaskServiceImpl::ParseDocument(::grpc::ServerContext* ctx,
                                              const wink::v1::ParseRequest* in,
                                              wink::v1::ParseReply* out)
{
  return task_service::generation::ParseDocument(ctx, in, out);
}

::grpc::Status TaskServiceImpl::RequestGeneration(::grpc::ServerContext* ctx,
                                                  const wink::v1::RequestGenerationRequest* in,
                                                  wink::v1::Generation* out)
{
  return task_service::generation::RequestGeneration(ctx, in, out);
}

::grpc::Status TaskServiceImpl::GetGenerations(::grpc::ServerContext* ctx,
                                               const wink::v1::GetGenerationsRequest* in,
                                               wink::v1::GetGenerationsReply* out)
{
  return task_service::generation::GetGenerations(ctx, in, out);
}

::grpc::Status TaskServiceImpl::GenerateStoryboard(::grpc::ServerContext* ctx,
                                                   const wink::v1::GenerateStoryboardRequest* in,
                                                   wink::v1::GenerateStoryboardReply* out)
{
  return task_service::generation::GenerateStoryboard(ctx, in, out);
}
