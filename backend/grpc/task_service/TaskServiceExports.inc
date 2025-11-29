::grpc::Status TaskServiceImpl::CreateExportJob(::grpc::ServerContext*, const wink::v1::CreateExportJobRequest* in,
                                                wink::v1::ExportJob* out)
{
  return task_service::exports::CreateExportJob(in, out);
}

::grpc::Status TaskServiceImpl::GetExportJob(::grpc::ServerContext*, const wink::v1::GetExportJobRequest* in,
                                             wink::v1::ExportJob* out)
{
  return task_service::exports::GetExportJob(in, out);
}

::grpc::Status TaskServiceImpl::ListExportJobs(::grpc::ServerContext*, const wink::v1::ListExportJobsRequest* in,
                                               wink::v1::ListExportJobsReply* out)
{
  return task_service::exports::ListExportJobs(in, out);
}

::grpc::Status TaskServiceImpl::DownloadExport(::grpc::ServerContext*, const wink::v1::DownloadExportRequest* in,
                                               wink::v1::DownloadExportReply* out)
{
  return task_service::exports::DownloadExport(in, out);
}

::grpc::Status TaskServiceImpl::DownloadFrame(::grpc::ServerContext*, const wink::v1::DownloadFrameRequest* in,
                                              wink::v1::DownloadFrameReply* out)
{
  return task_service::exports::DownloadFrame(in, out);
}

::grpc::Status TaskServiceImpl::ExportTask(::grpc::ServerContext*, const wink::v1::ExportTaskRequest* in,
                                           wink::v1::ExportTaskReply* out)
{
  return task_service::exports::ExportTask(in, out);
}
