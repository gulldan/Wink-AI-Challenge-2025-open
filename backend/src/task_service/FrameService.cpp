#include "FrameService.h"

#include <algorithm>
#include <sstream>
#include <vector>

#include "../../grpc/task_service/TaskServiceCommon.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::frames {

Status ListFrames(::grpc::ServerContext*, const wink::v1::ListFramesRequest* in,
                  wink::v1::ListFramesReply* out) {
  if (!in || in->scene_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "scene_id is required");
  }
  try {
    LOG_INFO("ListFrames scene_id=" << in->scene_id());
    auto frames = db::list_frames(in->scene_id());
    for (auto& frame : frames) *out->add_frames() = toProto(frame);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListFrames failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListFrames failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status CreateFrame(::grpc::ServerContext*, const wink::v1::CreateFrameRequest* in, wink::v1::Frame* out) {
  if (!in || in->scene_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "scene_id is required");
  }
  try {
    LOG_INFO("CreateFrame scene_id=" << in->scene_id());
    const std::string frameId = new_id();
    auto              dbFrame = frameFromInput(in->scene_id(), in->frame(), frameId);
    auto              created = db::append_frame(dbFrame);
    *out                      = toProto(created);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("CreateFrame failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("CreateFrame failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status InsertIntermediateFrame(::grpc::ServerContext*, const wink::v1::InsertIntermediateFrameRequest* in,
                               wink::v1::Frame* out) {
  if (!in || in->scene_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "scene_id is required");
  }
  if (!in->after_frame_id().empty()) {
    LOG_INFO("InsertIntermediateFrame scene_id=" << in->scene_id() << " after=" << in->after_frame_id());
  } else {
    LOG_INFO("InsertIntermediateFrame scene_id=" << in->scene_id() << " as first frame");
  }

  try {
    const std::string frameId = new_id();
    auto              dbFrame = frameFromInput(in->scene_id(), in->frame(), frameId);
    DbFrame           inserted;
    if (in->after_frame_id().empty()) {
      inserted = db::prepend_frame(dbFrame);
    } else {
      inserted = db::insert_frame_after(dbFrame, in->after_frame_id());
    }
    *out = toProto(inserted);
    return Status::OK;
  } catch (const std::runtime_error& e) {
    LOG_WARN(std::string("InsertIntermediateFrame rejected: ") + e.what());
    return Status(StatusCode::INVALID_ARGUMENT, e.what());
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("InsertIntermediateFrame failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("InsertIntermediateFrame failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status UpdateFrameMeta(::grpc::ServerContext*, const wink::v1::UpdateFrameMetaRequest* in,
                       wink::v1::Frame* out) {
  if (!in || in->frame_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "frame_id is required");
  }
  try {
    LOG_INFO("UpdateFrameMeta frame_id=" << in->frame_id());
    auto updated = db::update_frame_meta(in->frame_id(), frameFromInput(in->frame()));
    *out         = toProto(updated);
    return Status::OK;
  } catch (const std::runtime_error& e) {
    LOG_WARN(std::string("UpdateFrameMeta failed: ") + e.what());
    return Status(StatusCode::NOT_FOUND, e.what());
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("UpdateFrameMeta failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("UpdateFrameMeta failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status ReorderFrames(::grpc::ServerContext*, const wink::v1::ReorderFramesRequest* in,
                     wink::v1::ListFramesReply* out) {
  if (!in || in->scene_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "scene_id is required");
  }
  if (in->frame_ids_size() == 0) {
    return Status(StatusCode::INVALID_ARGUMENT, "frame_ids must not be empty");
  }

  std::vector<std::string> ids;
  ids.reserve(in->frame_ids_size());
  for (const auto& id : in->frame_ids()) ids.emplace_back(id);

  try {
    LOG_INFO("ReorderFrames scene_id=" << in->scene_id() << " count=" << ids.size());
    if (!db::reorder_frames(in->scene_id(), ids)) {
      LOG_WARN("ReorderFrames mismatch frame_ids scene_id=" << in->scene_id());
      return Status(StatusCode::FAILED_PRECONDITION, "frame_ids mismatch existing frames");
    }
    auto frames = db::list_frames(in->scene_id());
    for (auto& frame : frames) *out->add_frames() = toProto(frame);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ReorderFrames failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ReorderFrames failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status ListFrameComments(::grpc::ServerContext*, const wink::v1::ListFrameCommentsRequest* in,
                         wink::v1::ListFrameCommentsReply* out) {
  if (!in || in->frame_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "frame_id is required");
  }
  try {
    LOG_INFO("ListFrameComments frame_id=" << in->frame_id());
    auto comments = db::list_frame_comments(in->frame_id());
    for (auto& comment : comments) *out->add_comments() = toProto(comment);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListFrameComments failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListFrameComments failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status CreateFrameComment(::grpc::ServerContext*, const wink::v1::CreateFrameCommentRequest* in,
                          wink::v1::FrameComment* out) {
  if (!in || in->frame_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "frame_id is required");
  }
  if (in->message().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "message is required");
  }
  try {
    LOG_INFO("CreateFrameComment frame_id=" << in->frame_id());
    DbFrameComment comment;
    comment.id       = new_id();
    comment.frame_id = in->frame_id();
    comment.author   = in->author();
    comment.message  = in->message();
    auto created     = db::create_frame_comment(comment);
    *out             = toProto(created);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("CreateFrameComment failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("CreateFrameComment failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status DeleteFrameComment(::grpc::ServerContext*, const wink::v1::DeleteFrameCommentRequest* in,
                          wink::v1::DeleteFrameCommentReply*) {
  if (!in || in->comment_id().empty()) {
    return Status(StatusCode::INVALID_ARGUMENT, "comment_id is required");
  }
  try {
    LOG_INFO("DeleteFrameComment comment_id=" << in->comment_id());
    if (!db::delete_frame_comment(in->comment_id())) {
      return Status(StatusCode::NOT_FOUND, "comment not found");
    }
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("DeleteFrameComment failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("DeleteFrameComment failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::frames
