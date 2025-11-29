::grpc::Status TaskServiceImpl::ListTasks(::grpc::ServerContext* ctx,
                                          const wink::v1::ListTasksRequest* in,
                                          wink::v1::ListTasksReply* out)
{
  return task_service::tasks::ListTasks(ctx, in, out);
}

::grpc::Status TaskServiceImpl::GetTask(::grpc::ServerContext* ctx,
                                        const wink::v1::GetTaskRequest* in,
                                        wink::v1::Task* out)
{
  return task_service::tasks::GetTask(ctx, in, out);
}

::grpc::Status TaskServiceImpl::DeleteTask(::grpc::ServerContext* ctx,
                                           const wink::v1::DeleteTaskRequest* in,
                                           wink::v1::DeleteTaskReply* out)
{
  return task_service::tasks::DeleteTask(ctx, in, out);
}

::grpc::Status TaskServiceImpl::DeleteTaskById(const std::string& task_id)
{
  return task_service::tasks::DeleteTaskById(task_id);
}
