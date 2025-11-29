#pragma once
#include <grpcpp/grpcpp.h>
#include <string>
#include <wink/v1/task.grpc.pb.h>

class TaskServiceImpl final : public wink::v1::TaskService::Service {
 public:
  TaskServiceImpl();
  ::grpc::Status ParseDocument(::grpc::ServerContext*, const wink::v1::ParseRequest*,
                               wink::v1::ParseReply*) override;
  ::grpc::Status GetTask(::grpc::ServerContext*, const wink::v1::GetTaskRequest*, wink::v1::Task*) override;
  ::grpc::Status ListTasks(::grpc::ServerContext*, const wink::v1::ListTasksRequest*,
                           wink::v1::ListTasksReply*) override;
  ::grpc::Status ListScenes(::grpc::ServerContext*, const wink::v1::ListScenesRequest*,
                            wink::v1::ListScenesReply*) override;
  ::grpc::Status ListFrames(::grpc::ServerContext*, const wink::v1::ListFramesRequest*,
                            wink::v1::ListFramesReply*) override;
  ::grpc::Status CreateFrame(::grpc::ServerContext*, const wink::v1::CreateFrameRequest*,
                             wink::v1::Frame*) override;
  ::grpc::Status InsertIntermediateFrame(::grpc::ServerContext*,
                                         const wink::v1::InsertIntermediateFrameRequest*,
                                         wink::v1::Frame*) override;
  ::grpc::Status UpdateFrameMeta(::grpc::ServerContext*, const wink::v1::UpdateFrameMetaRequest*,
                                 wink::v1::Frame*) override;
  ::grpc::Status ReorderFrames(::grpc::ServerContext*, const wink::v1::ReorderFramesRequest*,
                               wink::v1::ListFramesReply*) override;
  ::grpc::Status ListFrameComments(::grpc::ServerContext*, const wink::v1::ListFrameCommentsRequest*,
                                   wink::v1::ListFrameCommentsReply*) override;
  ::grpc::Status CreateFrameComment(::grpc::ServerContext*, const wink::v1::CreateFrameCommentRequest*,
                                    wink::v1::FrameComment*) override;
  ::grpc::Status DeleteFrameComment(::grpc::ServerContext*, const wink::v1::DeleteFrameCommentRequest*,
                                    wink::v1::DeleteFrameCommentReply*) override;
  ::grpc::Status EditFrame(::grpc::ServerContext*, const wink::v1::EditFrameRequest*,
                           wink::v1::FrameJob*) override;
  ::grpc::Status AnimateFrame(::grpc::ServerContext*, const wink::v1::AnimateFrameRequest*,
                              wink::v1::FrameJob*) override;
  ::grpc::Status GetFrameJob(::grpc::ServerContext*, const wink::v1::GetFrameJobRequest*,
                             wink::v1::FrameJob*) override;
  ::grpc::Status ListFrameJobs(::grpc::ServerContext*, const wink::v1::ListFrameJobsRequest*,
                               wink::v1::ListFrameJobsReply*) override;
  ::grpc::Status ListFrameJobEvents(::grpc::ServerContext*, const wink::v1::ListFrameJobEventsRequest*,
                                    wink::v1::ListFrameJobEventsReply*) override;
  ::grpc::Status CreateExportJob(::grpc::ServerContext*, const wink::v1::CreateExportJobRequest*,
                                 wink::v1::ExportJob*) override;
  ::grpc::Status GetExportJob(::grpc::ServerContext*, const wink::v1::GetExportJobRequest*,
                              wink::v1::ExportJob*) override;
  ::grpc::Status ListExportJobs(::grpc::ServerContext*, const wink::v1::ListExportJobsRequest*,
                                wink::v1::ListExportJobsReply*) override;
  ::grpc::Status DownloadExport(::grpc::ServerContext*, const wink::v1::DownloadExportRequest*,
                                wink::v1::DownloadExportReply*) override;
  ::grpc::Status DownloadFrame(::grpc::ServerContext*, const wink::v1::DownloadFrameRequest*,
                               wink::v1::DownloadFrameReply*) override;
  ::grpc::Status SelectScene(::grpc::ServerContext*, const wink::v1::SelectSceneRequest*,
                             wink::v1::Task*) override;
  ::grpc::Status RateQuality(::grpc::ServerContext*, const wink::v1::RateQualityRequest*,
                             wink::v1::Scene*) override;
  ::grpc::Status DeleteTask(::grpc::ServerContext*, const wink::v1::DeleteTaskRequest*,
                            wink::v1::DeleteTaskReply*) override;
  static ::grpc::Status DeleteTaskById(const std::string& task_id);
  ::grpc::Status UpdateSceneEntities(::grpc::ServerContext*, const wink::v1::UpdateSceneEntitiesRequest*,
                                     wink::v1::Scene*) override;
  ::grpc::Status BatchUpdateShots(::grpc::ServerContext*, const wink::v1::BatchUpdateShotsRequest*,
                                  wink::v1::BatchUpdateShotsReply*) override;
  ::grpc::Status CreateShot(::grpc::ServerContext*, const wink::v1::CreateShotRequest*,
                            wink::v1::Shot*) override;
  ::grpc::Status UpdateShotScript(::grpc::ServerContext*, const wink::v1::UpdateShotScriptRequest*,
                                  wink::v1::Shot*) override;
  ::grpc::Status DeleteShot(::grpc::ServerContext*, const wink::v1::DeleteShotRequest*,
                            wink::v1::DeleteShotReply*) override;
  ::grpc::Status ListSceneAudit(::grpc::ServerContext*, const wink::v1::ListSceneAuditRequest*,
                                wink::v1::ListSceneAuditReply*) override;
  ::grpc::Status ListShotAudit(::grpc::ServerContext*, const wink::v1::ListShotAuditRequest*,
                               wink::v1::ListShotAuditReply*) override;
  ::grpc::Status ListJobs(::grpc::ServerContext*, const wink::v1::ListJobsRequest*,
                          wink::v1::ListJobsReply*) override;
  ::grpc::Status GetJob(::grpc::ServerContext*, const wink::v1::GetJobRequest*, wink::v1::Job*) override;
  ::grpc::Status RequestGeneration(::grpc::ServerContext*, const wink::v1::RequestGenerationRequest*,
                                   wink::v1::Generation*) override;
  ::grpc::Status GetGenerations(::grpc::ServerContext*, const wink::v1::GetGenerationsRequest*,
                                wink::v1::GetGenerationsReply*) override;
  ::grpc::Status ExportTask(::grpc::ServerContext*, const wink::v1::ExportTaskRequest*,
                            wink::v1::ExportTaskReply*) override;
  ::grpc::Status GenerateStoryboard(::grpc::ServerContext*, const wink::v1::GenerateStoryboardRequest*,
                                    wink::v1::GenerateStoryboardReply*) override;
  ::grpc::Status GetSceneProcessingStatus(::grpc::ServerContext*,
                                          const wink::v1::GetSceneProcessingStatusRequest*,
                                          wink::v1::GetSceneProcessingStatusReply*) override;
  ::grpc::Status ListNotifications(::grpc::ServerContext*, const wink::v1::ListNotificationsRequest*,
                                   wink::v1::ListNotificationsReply*) override;
  ::grpc::Status MarkNotificationRead(::grpc::ServerContext*, const wink::v1::MarkNotificationReadRequest*,
                                      wink::v1::MarkNotificationReadReply*) override;
  ::grpc::Status MarkAllNotificationsRead(::grpc::ServerContext*,
                                          const wink::v1::MarkAllNotificationsReadRequest*,
                                          wink::v1::MarkAllNotificationsReadReply*) override;
  ::grpc::Status ListImageStyles(::grpc::ServerContext*, const wink::v1::ListImageStylesRequest*,
                                 wink::v1::ListImageStylesReply*) override;
};

namespace image_job_worker {
void start();
void shutdown();
}  // namespace image_job_worker

namespace export_job_worker {
void start();
void shutdown();
}  // namespace export_job_worker
