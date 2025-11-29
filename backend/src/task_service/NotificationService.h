#pragma once

#include <grpcpp/grpcpp.h>
#include <wink/v1/task.grpc.pb.h>

namespace task_service::notifications {

::grpc::Status ListNotifications(::grpc::ServerContext*, const wink::v1::ListNotificationsRequest*,
                                 wink::v1::ListNotificationsReply*);
::grpc::Status MarkNotificationRead(::grpc::ServerContext*, const wink::v1::MarkNotificationReadRequest*,
                                    wink::v1::MarkNotificationReadReply*);
::grpc::Status MarkAllNotificationsRead(::grpc::ServerContext*,
                                        const wink::v1::MarkAllNotificationsReadRequest*,
                                        wink::v1::MarkAllNotificationsReadReply*);
::grpc::Status ListImageStyles(::grpc::ServerContext*, const wink::v1::ListImageStylesRequest*,
                               wink::v1::ListImageStylesReply*);

}  // namespace task_service::notifications
