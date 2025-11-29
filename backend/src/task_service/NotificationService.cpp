#include "NotificationService.h"

#include <optional>

#include "../../grpc/task_service/TaskServiceCommon.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::notifications {

Status ListNotifications(::grpc::ServerContext*, const wink::v1::ListNotificationsRequest* in,
                         wink::v1::ListNotificationsReply* out) {
  try {
    if (!in || !out) {
      return Status(StatusCode::INVALID_ARGUMENT, "invalid request");
    }

    std::optional<std::string> user_id;
    auto notifications = db::list_notifications(in->limit(), in->offset(), user_id, in->unread_only());

    for (const auto& notification : notifications) {
      auto* proto_notification = out->add_notifications();
      proto_notification->set_id(notification.id);
      proto_notification->set_type(notification.type);
      proto_notification->set_title(notification.title);
      proto_notification->set_message(notification.message);
      proto_notification->set_read(!notification.read_at.empty());
      proto_notification->set_related_job_id(notification.related_job_id);
      proto_notification->set_related_task_id(notification.related_task_id);
      proto_notification->set_related_scene_id(notification.related_scene_id);
      proto_notification->set_created_at(notification.created_at);
    }

    uint32_t unread_count = db::count_unread_notifications(user_id);
    out->set_unread_count(unread_count);

    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListNotifications failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListNotifications failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status MarkNotificationRead(::grpc::ServerContext*, const wink::v1::MarkNotificationReadRequest* in,
                            wink::v1::MarkNotificationReadReply* out) {
  try {
    if (!in || in->notification_id().empty()) {
      return Status(StatusCode::INVALID_ARGUMENT, "notification_id is required");
    }

    bool success = db::mark_notification_read(in->notification_id());
    if (out) {
      out->set_success(success);
    }

    return success ? Status::OK : Status(StatusCode::NOT_FOUND, "notification not found");
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("MarkNotificationRead failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("MarkNotificationRead failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status MarkAllNotificationsRead(::grpc::ServerContext*, const wink::v1::MarkAllNotificationsReadRequest*,
                                wink::v1::MarkAllNotificationsReadReply* out) {
  try {
    std::optional<std::string> user_id;
    bool                       success = db::mark_all_notifications_read(user_id);
    if (out) {
      out->set_success(success);
    }

    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("MarkAllNotificationsRead failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("MarkAllNotificationsRead failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

Status ListImageStyles(::grpc::ServerContext*, const wink::v1::ListImageStylesRequest*,
                       wink::v1::ListImageStylesReply* out) {
  try {
    LOG_INFO("ListImageStyles");
    const auto&             cfg = config::get();
    MLServiceClient::Config mlConfig;
    mlConfig.baseUrl = cfg.mlService.baseUrl.empty() ? "http://ml-service:8000" : cfg.mlService.baseUrl;
    mlConfig.timeoutSeconds = cfg.mlService.timeoutSeconds > 0 ? cfg.mlService.timeoutSeconds : 60;
    MLServiceClient mlClient(mlConfig);
    auto            profiles = mlClient.ListProfiles();
    auto            styles   = profiles.styles;
    if (styles.empty()) {
      styles = mlClient.ListStyles();
    }
    if (styles.empty()) {
      return Status(StatusCode::FAILED_PRECONDITION, "image styles are unavailable");
    }
    for (const auto& style : styles) {
      auto* item = out->add_styles();
      item->set_id(style.id);
      item->set_label(style.label);
      item->set_prompt(style.prompt);
    }
    for (const auto& profile : profiles.qualities) {
      auto* qp = out->add_quality_profiles();
      qp->set_id(profile.id);
      qp->set_label(profile.label);
      qp->set_description(profile.description);
      qp->set_width(profile.width);
      qp->set_height(profile.height);
      qp->set_num_inference_steps(profile.numInferenceSteps);
      qp->set_true_cfg_scale(profile.trueCfgScale);
    }
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("ListImageStyles failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("ListImageStyles failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::notifications
