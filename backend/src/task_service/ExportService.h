#pragma once

#include <grpcpp/grpcpp.h>
#include <wink/v1/task.grpc.pb.h>

namespace task_service::exports {

::grpc::Status CreateExportJob(const wink::v1::CreateExportJobRequest* in, wink::v1::ExportJob* out);
::grpc::Status GetExportJob(const wink::v1::GetExportJobRequest* in, wink::v1::ExportJob* out);
::grpc::Status ListExportJobs(const wink::v1::ListExportJobsRequest* in, wink::v1::ListExportJobsReply* out);
::grpc::Status DownloadExport(const wink::v1::DownloadExportRequest* in, wink::v1::DownloadExportReply* out);
::grpc::Status DownloadFrame(const wink::v1::DownloadFrameRequest* in, wink::v1::DownloadFrameReply* out);
::grpc::Status ExportTask(const wink::v1::ExportTaskRequest* in, wink::v1::ExportTaskReply* out);

}  // namespace task_service::exports
