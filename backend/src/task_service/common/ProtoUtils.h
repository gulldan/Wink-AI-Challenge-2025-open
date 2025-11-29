#pragma once

#include <string>
#include <vector>
#include <wink/v1/task.grpc.pb.h>

#include "../../Db.h"

namespace task_service {

wink::v1::Task            toProto(const DbTask& t);
wink::v1::Shot            toProto(const DbShot& s);
wink::v1::Scene           toProto(const DbScene& s);
wink::v1::SceneAuditEvent toProto(const SceneAuditEvent& e);
wink::v1::ShotAuditEvent  toProto(const ShotAuditEvent& e);
wink::v1::Generation      toProto(const DbGeneration& g);
wink::v1::Frame           toProto(const DbFrame& f);
wink::v1::FrameComment    toProto(const DbFrameComment& c);
wink::v1::ExportJob       toProto(const DbExportJob& job);
wink::v1::FrameJob        toProto(const DbFrameJob& job);
wink::v1::FrameJobEvent   toProto(const DbFrameJobEvent& event);
wink::v1::Job             toProto(const DbJob& job);

void applyShotScriptInput(const wink::v1::ShotScriptInput& script, DbShot& shot);
bool hasShotEntityOverrides(const wink::v1::ShotScriptInput& script);

DbFrame frameFromInput(const std::string& scene_id, const wink::v1::FrameInput& input, const std::string& id);
DbFrame frameFromInput(const wink::v1::FrameInput& input);

std::string scenesPreviewJson(const DbTask& task, const std::vector<DbScene>& scenes);
std::string json_escape(const std::string& s);

}  // namespace task_service
