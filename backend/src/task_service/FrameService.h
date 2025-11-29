#pragma once

#include <grpcpp/grpcpp.h>
#include <wink/v1/task.grpc.pb.h>

namespace task_service::frames {

::grpc::Status ListFrames(::grpc::ServerContext*, const wink::v1::ListFramesRequest*,
                          wink::v1::ListFramesReply*);
::grpc::Status CreateFrame(::grpc::ServerContext*, const wink::v1::CreateFrameRequest*, wink::v1::Frame*);
::grpc::Status InsertIntermediateFrame(::grpc::ServerContext*,
                                       const wink::v1::InsertIntermediateFrameRequest*, wink::v1::Frame*);
::grpc::Status UpdateFrameMeta(::grpc::ServerContext*, const wink::v1::UpdateFrameMetaRequest*,
                               wink::v1::Frame*);
::grpc::Status ReorderFrames(::grpc::ServerContext*, const wink::v1::ReorderFramesRequest*,
                             wink::v1::ListFramesReply*);
::grpc::Status ListFrameComments(::grpc::ServerContext*, const wink::v1::ListFrameCommentsRequest*,
                                 wink::v1::ListFrameCommentsReply*);
::grpc::Status CreateFrameComment(::grpc::ServerContext*, const wink::v1::CreateFrameCommentRequest*,
                                  wink::v1::FrameComment*);
::grpc::Status DeleteFrameComment(::grpc::ServerContext*, const wink::v1::DeleteFrameCommentRequest*,
                                  wink::v1::DeleteFrameCommentReply*);

}  // namespace task_service::frames
