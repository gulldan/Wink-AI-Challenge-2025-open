::grpc::Status TaskServiceImpl::ListScenes(::grpc::ServerContext* ctx,
                                           const wink::v1::ListScenesRequest* in,
                                           wink::v1::ListScenesReply* out)
{
  return task_service::scenes::ListScenes(ctx, in, out);
}

::grpc::Status TaskServiceImpl::SelectScene(::grpc::ServerContext* ctx,
                                            const wink::v1::SelectSceneRequest* in,
                                            wink::v1::Task* out)
{
  return task_service::scenes::SelectScene(ctx, in, out);
}

::grpc::Status TaskServiceImpl::RateQuality(::grpc::ServerContext* ctx,
                                            const wink::v1::RateQualityRequest* in,
                                            wink::v1::Scene* out)
{
  return task_service::scenes::RateQuality(ctx, in, out);
}

::grpc::Status TaskServiceImpl::UpdateSceneEntities(::grpc::ServerContext* ctx,
                                                    const wink::v1::UpdateSceneEntitiesRequest* in,
                                                    wink::v1::Scene* out)
{
  return task_service::scenes::UpdateSceneEntities(ctx, in, out);
}

::grpc::Status TaskServiceImpl::BatchUpdateShots(::grpc::ServerContext* ctx,
                                                 const wink::v1::BatchUpdateShotsRequest* in,
                                                 wink::v1::BatchUpdateShotsReply* out)
{
  return task_service::scenes::BatchUpdateShots(ctx, in, out);
}

::grpc::Status TaskServiceImpl::CreateShot(::grpc::ServerContext* ctx,
                                           const wink::v1::CreateShotRequest* in,
                                           wink::v1::Shot* out)
{
  return task_service::scenes::CreateShot(ctx, in, out);
}

::grpc::Status TaskServiceImpl::UpdateShotScript(::grpc::ServerContext* ctx,
                                                 const wink::v1::UpdateShotScriptRequest* in,
                                                 wink::v1::Shot* out)
{
  return task_service::scenes::UpdateShotScript(ctx, in, out);
}

::grpc::Status TaskServiceImpl::DeleteShot(::grpc::ServerContext* ctx,
                                           const wink::v1::DeleteShotRequest* in,
                                           wink::v1::DeleteShotReply* out)
{
  return task_service::scenes::DeleteShot(ctx, in, out);
}

::grpc::Status TaskServiceImpl::ListSceneAudit(::grpc::ServerContext* ctx,
                                               const wink::v1::ListSceneAuditRequest* in,
                                               wink::v1::ListSceneAuditReply* out)
{
  return task_service::scenes::ListSceneAudit(ctx, in, out);
}

::grpc::Status TaskServiceImpl::ListShotAudit(::grpc::ServerContext* ctx,
                                              const wink::v1::ListShotAuditRequest* in,
                                              wink::v1::ListShotAuditReply* out)
{
  return task_service::scenes::ListShotAudit(ctx, in, out);
}

::grpc::Status TaskServiceImpl::GetSceneProcessingStatus(::grpc::ServerContext* ctx,
                                                          const wink::v1::GetSceneProcessingStatusRequest* in,
                                                          wink::v1::GetSceneProcessingStatusReply* out)
{
  return task_service::scenes::GetSceneProcessingStatus(ctx, in, out);
}
