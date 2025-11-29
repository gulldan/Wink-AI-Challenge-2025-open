#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <wink/v1/task.grpc.pb.h>

#include "../../Db.h"
#include "../../minio/MinioS3.h"

namespace task_service {

struct FrameExportContext {
  DbFrame                     frame;
  const DbScene*              scene = nullptr;
  std::string                 storage_key;
  std::string                 image_bytes;
  std::string                 filename;
  std::vector<DbFrameComment> comments;
};

struct ExportSelection {
  std::vector<std::string> frame_ids;
  std::string              scene_id;
  bool                     include_all_scenes = false;
  uint32_t                 max_frames         = 0;
};

struct ExportArtifact {
  std::vector<FrameExportContext> frames;
  std::string                     data;
  std::string                     extension;
  std::string                     contentType;
};

struct SceneCache {
  std::vector<std::shared_ptr<DbScene>>                     ordered;
  std::unordered_map<std::string, std::shared_ptr<DbScene>> byId;

  void seed(const std::vector<DbScene>& scenes) {
    for (const auto& scene : scenes) add(scene);
  }

  const DbScene* add(const DbScene& scene) {
    auto ptr = std::make_shared<DbScene>(scene);
    ordered.push_back(ptr);
    byId[ptr->id] = ptr;
    return ptr.get();
  }

  const DbScene* get(const std::string& id) {
    auto it = byId.find(id);
    if (it == byId.end())
      return nullptr;
    return it->second.get();
  }

  const DbScene* ensure(const DbScene& scene) {
    if (auto existing = get(scene.id))
      return existing;
    return add(scene);
  }

  const DbScene* fetch(const std::string& id, const DbTask& task) {
    if (auto existing = get(id))
      return existing;
    auto scene = db::get_scene(id);
    if (!scene || scene->task_id != task.id)
      return nullptr;
    return add(*scene);
  }
};

std::unordered_map<std::string, DbGeneration> buildGenerationMap(const DbTask& task);
ExportSelection                               buildSelectionForJob(const DbExportJob& job);
bool                                          buildExportArtifact(const DbTask& task, SceneCache& sceneCache,
                                                                  const std::unordered_map<std::string, DbGeneration>& generationMap,
                                                                  const ExportSelection& selection, wink::v1::ExportFormat format, uint32_t frameLimit,
                                                                  MinioS3Adapter* s3, const std::string& bucket, ExportArtifact& out,
                                                                  std::string& error);
std::string buildExportMetadata(const DbTask& task, const DbExportJob& job, const DbScene* scene);
std::string exportObjectKey(const DbExportJob& job, const std::string& extension);

}  // namespace task_service
