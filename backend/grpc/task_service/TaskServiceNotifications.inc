::grpc::Status TaskServiceImpl::ListNotifications(::grpc::ServerContext* ctx,
                                                   const wink::v1::ListNotificationsRequest* in,
                                                   wink::v1::ListNotificationsReply* out)
{
  return task_service::notifications::ListNotifications(ctx, in, out);
}

::grpc::Status TaskServiceImpl::MarkNotificationRead(::grpc::ServerContext* ctx,
                                                      const wink::v1::MarkNotificationReadRequest* in,
                                                      wink::v1::MarkNotificationReadReply* out)
{
  return task_service::notifications::MarkNotificationRead(ctx, in, out);
}

::grpc::Status TaskServiceImpl::MarkAllNotificationsRead(::grpc::ServerContext* ctx,
                                                         const wink::v1::MarkAllNotificationsReadRequest* in,
                                                         wink::v1::MarkAllNotificationsReadReply* out)
{
  return task_service::notifications::MarkAllNotificationsRead(ctx, in, out);
}

::grpc::Status TaskServiceImpl::ListImageStyles(::grpc::ServerContext* ctx,
                                                const wink::v1::ListImageStylesRequest* in,
                                                wink::v1::ListImageStylesReply* out)
{
  return task_service::notifications::ListImageStyles(ctx, in, out);
}
