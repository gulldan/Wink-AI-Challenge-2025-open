#pragma once

#include <grpcpp/grpcpp.h>
#include <string>
#include <wink/v1/task.grpc.pb.h>

namespace task_service::tasks {

::grpc::Status ListTasks(::grpc::ServerContext*, const wink::v1::ListTasksRequest*,
                         wink::v1::ListTasksReply*);
::grpc::Status GetTask(::grpc::ServerContext*, const wink::v1::GetTaskRequest*, wink::v1::Task*);
::grpc::Status DeleteTask(::grpc::ServerContext*, const wink::v1::DeleteTaskRequest*,
                          wink::v1::DeleteTaskReply*);
::grpc::Status DeleteTaskById(const std::string& task_id);

}  // namespace task_service::tasks
