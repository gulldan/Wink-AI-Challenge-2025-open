#pragma once

#include <grpcpp/grpcpp.h>
#include <wink/v1/task.grpc.pb.h>

namespace task_service::scenes {

::grpc::Status ListScenes(::grpc::ServerContext*, const wink::v1::ListScenesRequest*,
                          wink::v1::ListScenesReply*);
::grpc::Status SelectScene(::grpc::ServerContext*, const wink::v1::SelectSceneRequest*, wink::v1::Task*);
::grpc::Status RateQuality(::grpc::ServerContext*, const wink::v1::RateQualityRequest*, wink::v1::Scene*);
::grpc::Status UpdateSceneEntities(::grpc::ServerContext*, const wink::v1::UpdateSceneEntitiesRequest*,
                                   wink::v1::Scene*);
::grpc::Status BatchUpdateShots(::grpc::ServerContext*, const wink::v1::BatchUpdateShotsRequest*,
                                wink::v1::BatchUpdateShotsReply*);
::grpc::Status CreateShot(::grpc::ServerContext*, const wink::v1::CreateShotRequest*, wink::v1::Shot*);
::grpc::Status UpdateShotScript(::grpc::ServerContext*, const wink::v1::UpdateShotScriptRequest*,
                                wink::v1::Shot*);
::grpc::Status DeleteShot(::grpc::ServerContext*, const wink::v1::DeleteShotRequest*,
                          wink::v1::DeleteShotReply*);
::grpc::Status ListSceneAudit(::grpc::ServerContext*, const wink::v1::ListSceneAuditRequest*,
                              wink::v1::ListSceneAuditReply*);
::grpc::Status ListShotAudit(::grpc::ServerContext*, const wink::v1::ListShotAuditRequest*,
                             wink::v1::ListShotAuditReply*);
::grpc::Status GetSceneProcessingStatus(::grpc::ServerContext*,
                                        const wink::v1::GetSceneProcessingStatusRequest*,
                                        wink::v1::GetSceneProcessingStatusReply*);

}  // namespace task_service::scenes
