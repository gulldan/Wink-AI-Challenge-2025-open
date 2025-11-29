::grpc::Status TaskServiceImpl::ListFrames(::grpc::ServerContext* ctx,
                                           const wink::v1::ListFramesRequest* in,
                                           wink::v1::ListFramesReply* out)
{
  return task_service::frames::ListFrames(ctx, in, out);
}

::grpc::Status TaskServiceImpl::CreateFrame(::grpc::ServerContext* ctx,
                                            const wink::v1::CreateFrameRequest* in,
                                            wink::v1::Frame* out)
{
  return task_service::frames::CreateFrame(ctx, in, out);
}

::grpc::Status TaskServiceImpl::InsertIntermediateFrame(
    ::grpc::ServerContext* ctx, const wink::v1::InsertIntermediateFrameRequest* in, wink::v1::Frame* out)
{
  return task_service::frames::InsertIntermediateFrame(ctx, in, out);
}

::grpc::Status TaskServiceImpl::UpdateFrameMeta(::grpc::ServerContext* ctx,
                                                const wink::v1::UpdateFrameMetaRequest* in,
                                                wink::v1::Frame* out)
{
  return task_service::frames::UpdateFrameMeta(ctx, in, out);
}

::grpc::Status TaskServiceImpl::ReorderFrames(::grpc::ServerContext* ctx,
                                              const wink::v1::ReorderFramesRequest* in,
                                              wink::v1::ListFramesReply* out)
{
  return task_service::frames::ReorderFrames(ctx, in, out);
}

::grpc::Status TaskServiceImpl::ListFrameComments(::grpc::ServerContext* ctx,
                                                  const wink::v1::ListFrameCommentsRequest* in,
                                                  wink::v1::ListFrameCommentsReply* out)
{
  return task_service::frames::ListFrameComments(ctx, in, out);
}

::grpc::Status TaskServiceImpl::CreateFrameComment(::grpc::ServerContext* ctx,
                                                   const wink::v1::CreateFrameCommentRequest* in,
                                                   wink::v1::FrameComment* out)
{
  return task_service::frames::CreateFrameComment(ctx, in, out);
}

::grpc::Status TaskServiceImpl::DeleteFrameComment(::grpc::ServerContext* ctx,
                                                   const wink::v1::DeleteFrameCommentRequest* in,
                                                   wink::v1::DeleteFrameCommentReply* out)
{
  return task_service::frames::DeleteFrameComment(ctx, in, out);
}
