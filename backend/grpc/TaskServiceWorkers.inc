
namespace
{
  using RawFieldList = std::vector<std::pair<std::string, std::string>>;
  using RawEntry = std::pair<std::string, RawFieldList>;
  using RawStream = std::pair<std::string, std::vector<RawEntry>>;

  void ensure_image_group(sw::redis::Redis& redis, const config::Redis& cfg)
  {
    try {
      redis.xgroup_create(cfg.imageStream, cfg.imageConsumerGroup, "$", true);
      LOG_INFO("ImageJobWorker: created consumer group " << cfg.imageConsumerGroup);
    } catch (const sw::redis::ReplyError& e) {
      std::string msg = e.what();
      if (msg.find("BUSYGROUP") == std::string::npos) {
        throw;
      }
    }
  }

  bool parseImageJobPayload(const RawEntry& entry, ImageJobPayload& out)
  {
    std::unordered_map<std::string, std::string> map;
    for (const auto& fv : entry.second) {
      map.emplace(fv.first, fv.second);
    }
    auto get = [&map](const char* key) -> std::optional<std::string> {
      auto it = map.find(key);
      if (it == map.end()) return std::nullopt;
      return it->second;
    };
    auto jobId = get("job_id");
    auto taskId = get("task_id");
    auto sceneId = get("scene_id");
    auto quality = get("quality");
    if (!jobId || !taskId || !sceneId || !quality) {
      return false;
    }
    out.jobId = *jobId;
    out.taskId = *taskId;
    out.sceneId = *sceneId;
    try {
      out.quality = std::stoi(*quality);
    }
    catch (...) {
      return false;
    }
    out.style = get("style").value_or(std::string());
    out.regenerateExisting = get("regenerate_existing").value_or("0") == "1";
    out.shotIds.clear();
    if (auto ids = get("shot_ids")) {
      std::istringstream ss(*ids);
      std::string token;
      while (std::getline(ss, token, ',')) {
        if (!token.empty()) out.shotIds.push_back(token);
      }
    }
    if (auto widthStr = get("width")) {
      try {
        out.width = std::stoi(*widthStr);
      } catch (...) {
        out.width = 0;
      }
    }
    if (auto heightStr = get("height")) {
      try {
        out.height = std::stoi(*heightStr);
      } catch (...) {
        out.height = 0;
      }
    }
    if (auto stepsStr = get("num_inference_steps")) {
      try {
        out.numInferenceSteps = std::stoi(*stepsStr);
      } catch (...) {
        out.numInferenceSteps = 0;
      }
    }
    if (auto cfgStr = get("true_cfg_scale")) {
      try {
        out.trueCfgScale = std::stod(*cfgStr);
      } catch (...) {
        out.trueCfgScale = 0.0;
      }
    }
    if (auto negStr = get("negative_prompt")) {
      out.negativePrompt = *negStr;
    } else {
      out.negativePrompt.clear();
    }
    out.seed = -1;
    if (auto seedStr = get("seed")) {
      try {
        out.seed = std::stoi(*seedStr);
      } catch (...) {
        out.seed = -1;
      }
    }
    return true;
  }

  enum class JobRunState
  {
    Success,
    RetryableFailure,
    PermanentFailure,
  };

  struct JobRunResult
  {
    JobRunState state = JobRunState::Success;
    std::string message;
    std::string metadata;
  };

  void mark_image_job_failed(const ImageJobPayload& payload, const std::string& message)
  {
    try {
      auto jobRecord = db::get_job(payload.jobId);
      db::update_job_status(payload.jobId, kJobStatusFailed, 100, message, "");
      if (jobRecord) {
        create_notification_for_job(payload.jobId, kJobStatusFailed, jobRecord->job_type,
                                    jobRecord->task_id, jobRecord->metadata, message);
      }
    } catch (const std::exception& ex) {
      LOG_WARN("ImageJobWorker: failed to update job status id=" << payload.jobId << " error=" << ex.what());
    }
  }

  JobRunResult processImageJob(const ImageJobPayload& payload)
  {
    auto jobRecord = db::get_job(payload.jobId);
    if (!jobRecord) {
      LOG_WARN("ImageJobWorker: job not found id=" << payload.jobId);
      return {JobRunState::PermanentFailure, "job not found"};
    }

    auto task = db::get_task(payload.taskId);
    if (!task) {
      LOG_WARN("ImageJobWorker: task not found task_id=" << payload.taskId);
      return {JobRunState::PermanentFailure, "task not found"};
    }

    auto scenes = db::list_scenes(payload.taskId);
    if (scenes.empty()) {
      LOG_WARN("ImageJobWorker: task not parsed yet task_id=" << payload.taskId);
      return {JobRunState::PermanentFailure, "task not parsed yet"};
    }

    DbScene* targetScene = nullptr;
    for (auto& scene : scenes) {
      if (scene.id == payload.sceneId) {
        targetScene = &scene;
        break;
      }
    }
    if (!targetScene) {
      LOG_WARN("ImageJobWorker: scene not found scene_id=" << payload.sceneId);
      return {JobRunState::PermanentFailure, "scene not found"};
    }

    auto shots = db::list_shots(payload.sceneId);
    if (shots.empty()) {
      LOG_WARN("ImageJobWorker: scene has no shots scene_id=" << payload.sceneId);
      return {JobRunState::PermanentFailure, "scene has no shots - run GenerateStoryboard first"};
    }

    std::vector<DbShot> targetShots;
    if (!payload.shotIds.empty()) {
      std::unordered_map<std::string, DbShot> shotById;
      shotById.reserve(shots.size());
      for (const auto& shot : shots) {
        shotById.emplace(shot.id, shot);
      }
      for (const auto& id : payload.shotIds) {
        auto it = shotById.find(id);
        if (it != shotById.end()) {
          targetShots.push_back(it->second);
        }
      }
      if (targetShots.empty()) {
        LOG_WARN("ImageJobWorker: requested shots not found job_id=" << payload.jobId);
        return {JobRunState::PermanentFailure, "requested shots not found"};
      }
      std::sort(targetShots.begin(), targetShots.end(),
                [](const DbShot& a, const DbShot& b) { return a.index < b.index; });
    } else {
      targetShots = shots;
    }

    const bool regenerateExisting = payload.regenerateExisting;
    std::unordered_map<uint32_t, DbFrame> framesByIndex;
    if (regenerateExisting) {
      auto existingFrames = db::list_frames(payload.sceneId);
      for (const auto& frame : existingFrames) {
        framesByIndex.emplace(frame.index, frame);
      }
    }

    std::string baseStyle = payload.style;
    if (baseStyle.empty()) {
      baseStyle = qualityToStyle(payload.quality);
    }
    if (baseStyle.empty()) {
      baseStyle = "doc_handheld";
    }

    const auto& cfg = config::get();
    auto s3 = makeS3();
    s3->ensureBucket(cfg.minio.bucket);

    MLServiceClient::Config mlConfig;
    mlConfig.baseUrl = cfg.mlService.baseUrl.empty() ? "http://ml-service:8000" : cfg.mlService.baseUrl;
    mlConfig.timeoutSeconds = cfg.mlService.timeoutSeconds > 0 ? cfg.mlService.timeoutSeconds : 120;
    MLServiceClient mlClient(mlConfig);

    std::error_code ec;
    fs::path baseDir =
        cfg.limits.uploadsDir.empty() ? fs::temp_directory_path() : fs::path(cfg.limits.uploadsDir);
    fs::create_directories(baseDir, ec);

    std::vector<DbFrame> generatedFrames;
    DbGeneration firstGeneration;
    bool hasFirstGeneration = false;

    for (size_t i = 0; i < targetShots.size(); ++i) {
      const auto& shot = targetShots[i];
      int progressBase = 10 + (80 * i / targetShots.size());
      db::update_job_status(payload.jobId, kJobStatusRunning, progressBase, "", "");

      std::string prompt = buildImagePrompt(*targetScene, &shot);
      if (prompt.empty()) {
        prompt = buildImagePrompt(*targetScene);
      }
      if (prompt.empty()) {
        LOG_WARN("ImageJobWorker: skipping shot " << shot.id << " - empty prompt");
        continue;
      }

      std::string style = baseStyle;
      if (!shot.visual_style.empty()) {
        style = shot.visual_style;
      }

      MLServiceClient::GenerateRequest mlRequest;
      mlRequest.prompt = prompt;
      mlRequest.style = style;
      mlRequest.width = payload.width > 0 ? payload.width : 1024;
      mlRequest.height = payload.height > 0 ? payload.height : 1024;
      mlRequest.numInferenceSteps = payload.numInferenceSteps > 0 ? payload.numInferenceSteps : 20;
      mlRequest.trueCfgScale = payload.trueCfgScale > 0.0 ? static_cast<float>(payload.trueCfgScale) : 3.5f;
      mlRequest.seed = payload.seed > 0 ? payload.seed : -1;
      mlRequest.negativePrompt = payload.negativePrompt;

      auto mlResult = mlClient.Generate(mlRequest);
      if (!mlResult.success || mlResult.imagesBase64.empty()) {
        const std::string error = mlResult.errorMessage.empty() ? "ML service failed" : mlResult.errorMessage;
        LOG_ERROR("ImageJobWorker: ML service failed for shot " << shot.id << ": " << error);
        continue;
      }

      std::vector<unsigned char> imageData = base64Decode(mlResult.imagesBase64[0]);
      if (imageData.empty()) {
        LOG_ERROR("ImageJobWorker: failed to decode image for shot " << shot.id);
        continue;
      }

      fs::path tmp = baseDir / ("gen-" + new_id() + ".png");
      {
        std::ofstream f(tmp, std::ios::binary);
        f.write(reinterpret_cast<const char*>(imageData.data()), imageData.size());
        if (!f.good()) {
          LOG_ERROR("ImageJobWorker: failed to write temp file for shot " << shot.id);
          continue;
        }
      }

      std::string key = "gen/" + payload.taskId + "/" + payload.sceneId + "/" + shot.id + "-" + new_id() + ".png";
      if (!s3->putObject(cfg.minio.bucket, key.c_str(), tmp.string().c_str(), "image/png")) {
        fs::remove(tmp, ec);
        LOG_ERROR("ImageJobWorker: s3 put failed for shot " << shot.id);
        continue;
      }
      fs::remove(tmp, ec);

      DbGeneration g;
      g.id = new_id();
      g.task_id = payload.taskId;
      g.scene_id = payload.sceneId;
      g.quality = payload.quality;
      g.storage_key = key;
      g.image_url = s3->presignGetUrl(cfg.minio.bucket, key, 3600);
      auto savedGeneration = db::insert_generation(g);

      if (!hasFirstGeneration) {
        firstGeneration = savedGeneration;
        hasFirstGeneration = true;
      }

      DbFrame frame;
      frame.id = new_id();
      frame.scene_id = payload.sceneId;
      frame.generation_id = savedGeneration.id;
      frame.index = shot.index;
      frame.title = shot.description.substr(0, 100);
      frame.description = shot.description;
      frame.notes = "Camera: " + shot.camera + ", Action: " + shot.action;
      frame.image_url = savedGeneration.image_url;
      frame.author = "system";

      if (regenerateExisting) {
        auto existing = framesByIndex.find(shot.index);
        if (existing != framesByIndex.end()) {
          DbFrame updatedFrame = existing->second;
          updatedFrame.previous_image_url = existing->second.image_url;
          updatedFrame.image_url = savedGeneration.image_url;
          updatedFrame.generation_id = savedGeneration.id;
          updatedFrame.author = "system";
          auto refreshed = db::update_frame_meta(updatedFrame.id, updatedFrame);
          generatedFrames.push_back(refreshed);
          LOG_INFO("ImageJobWorker: updated frame " << refreshed.id << " for shot " << shot.id);
          continue;
        }
      }

      auto savedFrame = db::append_frame(frame);
      generatedFrames.push_back(savedFrame);
      LOG_INFO("ImageJobWorker: created frame " << savedFrame.id << " for shot " << shot.id);
    }

    if (generatedFrames.empty()) {
      LOG_WARN("ImageJobWorker: ML service failed to generate frames job_id=" << payload.jobId);
      return {JobRunState::RetryableFailure, "failed to generate any images"};
    }

    db::update_job_status(payload.jobId, kJobStatusSucceeded, 100, "", "");
    create_notification_for_job(payload.jobId, kJobStatusSucceeded, jobRecord->job_type,
                                jobRecord->task_id, jobRecord->metadata);
    LOG_INFO("ImageJobWorker: completed job_id=" << payload.jobId
             << " generated=" << generatedFrames.size() << " frames");
    return {JobRunState::Success, ""};
  }

  void worker_loop(int index, std::atomic<bool>& stopFlag)
  {
    auto& redis = redis_client::instance();
    const auto& cfg = config::get().redis;
    ensure_image_group(redis, cfg);
    const std::string consumerName = "image-" + std::to_string(index);

    while (!stopFlag.load()) {
      try {
        std::vector<std::pair<std::string, std::string>> request{{cfg.imageStream, ">"}};
        std::vector<RawStream> streams;
        redis.xreadgroup(
            cfg.imageConsumerGroup,
            consumerName,
            request.begin(),
            request.end(),
            std::back_inserter(streams));

        if (streams.empty()) {
          std::this_thread::sleep_for(std::chrono::milliseconds(200));
          continue;
        }

        for (auto& stream : streams) {
          for (auto& entry : stream.second) {
            ImageJobPayload payload;
            if (!parseImageJobPayload(entry, payload)) {
              LOG_ERROR("ImageJobWorker: malformed payload, ack id=" << entry.first);
              redis.xack(cfg.imageStream, cfg.imageConsumerGroup, entry.first);
              redis.xdel(cfg.imageStream, entry.first);
              continue;
            }

            bool success = false;
            const int maxAttempts = 3;
            std::chrono::milliseconds baseDelay(500);
            for (int attempt = 1; attempt <= maxAttempts; ++attempt) {
              JobRunResult result;
              try {
                result = processImageJob(payload);
              }
              catch (const std::exception& ex) {
                LOG_ERROR("ImageJobWorker: processing failed job_id=" << payload.jobId << " error=" << ex.what());
                result = {JobRunState::RetryableFailure, ex.what()};
              }

              if (result.state == JobRunState::Success) {
                success = true;
                break;
              }

              const bool permanent = result.state == JobRunState::PermanentFailure;
              const bool lastAttempt = permanent || attempt == maxAttempts;
              if (lastAttempt) {
                const std::string message = result.message.empty() ? "processing failed" : result.message;
                mark_image_job_failed(payload, message);
                success = false;
                break;
              }

              auto delay = baseDelay * (1 << (attempt - 1));
              LOG_WARN("ImageJobWorker: retrying job_id=" << payload.jobId << " attempt=" << attempt
                                                           << "/" << maxAttempts << " after " << delay.count()
                                                           << "ms");
              std::this_thread::sleep_for(delay);
            }

            try {
              redis.xack(cfg.imageStream, cfg.imageConsumerGroup, entry.first);
              redis.xdel(cfg.imageStream, entry.first);
            } catch (const std::exception& ex) {
              LOG_ERROR("ImageJobWorker: failed to ack/delete entry: " << ex.what());
            }

            if (!success) {
              LOG_WARN("ImageJobWorker: job_id=" << payload.jobId << " finished with errors");
            }
          }
        }
      }
      catch (const std::exception& ex) {
        if (stopFlag.load()) break;
        LOG_ERROR("ImageJobWorker: redis loop error: " << ex.what());
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
      }
    }
  }
} // namespace

namespace image_job_worker
{
  namespace
  {
    std::vector<std::thread> g_threads;
    std::atomic<bool> g_stop{false};
  }

  void start()
  {
    const int threadCount = config::get().workers.imageThreads;
    if (threadCount <= 0) {
      LOG_INFO("ImageJobWorker: disabled (IMAGE_WORKER_THREADS<=0)");
      return;
    }
    redis_client::init();
    g_stop.store(false);
    g_threads.reserve(threadCount);
    for (int i = 0; i < threadCount; ++i) {
      g_threads.emplace_back(worker_loop, i, std::ref(g_stop));
    }
    LOG_INFO("ImageJobWorker: started " << threadCount << " worker thread(s)");
  }

  void shutdown()
  {
    g_stop.store(true);
    for (auto& t : g_threads) {
      if (t.joinable()) {
        t.join();
      }
    }
    g_threads.clear();
    LOG_INFO("ImageJobWorker: stopped");
  }
}

namespace
{
  void ensure_export_group(sw::redis::Redis& redis, const config::Redis& cfg)
  {
    try {
      redis.xgroup_create(cfg.exportStream, cfg.exportConsumerGroup, "$", true);
      LOG_INFO("ExportJobWorker: created consumer group " << cfg.exportConsumerGroup);
    } catch (const sw::redis::ReplyError& e) {
      std::string msg = e.what();
      if (msg.find("BUSYGROUP") == std::string::npos) {
        throw;
      }
    }
  }

  bool parseExportJobPayload(const RawEntry& entry, std::string& jobId)
  {
    for (const auto& field : entry.second) {
      if (field.first == "job_id") {
        jobId = field.second;
      }
    }
    return !jobId.empty();
  }

  void mark_export_job_failed(const DbExportJob& job, const std::string& metadata, const std::string& message)
  {
    try {
      db::update_export_job_status(job.id, kExportJobStatusFailed, 100, message);
      create_notification_for_job(job.id, kJobStatusFailed, kJobTypeExport, job.task_id, metadata, message);
    } catch (const std::exception& ex) {
      LOG_WARN("ExportJobWorker: failed to update job status id=" << job.id << " error=" << ex.what());
    }
  }

  JobRunResult processExportJob(const DbExportJob& job)
  {
    auto fallbackMetadata = [&](const std::string& taskId) {
      std::ostringstream out;
      out << "{";
      bool first = true;
      appendField(out, first, [&] { out << "\"task_id\":\"" << json_escape(taskId) << "\""; });
      if (!job.scene_id.empty()) {
        appendField(out, first, [&] { out << "\"scene_id\":\"" << json_escape(job.scene_id) << "\""; });
      }
      out << "}";
      return out.str();
    };

    auto task = db::get_task(job.task_id);
    if (!task) {
      const std::string metadata = fallbackMetadata(job.task_id);
      LOG_WARN("ExportJobWorker: task not found task_id=" << job.task_id);
      return {JobRunState::PermanentFailure, "task not found", metadata};
    }

    std::optional<DbScene> exportScene;
    if (!job.scene_id.empty())
      exportScene = db::get_scene(job.scene_id);
    const std::string metadata = buildExportMetadata(*task, job, exportScene ? &*exportScene : nullptr);

    db::update_export_job_status(job.id, kExportJobStatusRunning, 25, "");
    create_notification_for_job(job.id, kJobStatusRunning, kJobTypeExport, job.task_id, metadata);

    auto s3 = makeS3();
    if (!s3) {
      LOG_ERROR("ExportJobWorker: storage not configured");
      return {JobRunState::PermanentFailure, "storage not configured", metadata};
    }

    const auto& cfg = config::get();
    s3->ensureBucket(cfg.minio.bucket);

    SceneCache sceneCache;
    auto scenes = db::list_scenes(task->id);
    sceneCache.seed(scenes);
    auto generationMap = buildGenerationMap(*task);

    ExportSelection selection = buildSelectionForJob(job);
    ExportArtifact artifact;
    std::string buildError;
    const uint32_t frameLimit = cfg.limits.maxExportFrames ? cfg.limits.maxExportFrames : 200u;
    auto format = static_cast<wink::v1::ExportFormat>(job.format);
    if (!buildExportArtifact(*task, sceneCache, generationMap, selection, format, frameLimit, s3.get(),
                             cfg.minio.bucket, artifact, buildError)) {
      LOG_ERROR("ExportJobWorker: failed to build artifact job_id=" << job.id << " error=" << buildError);
      return {JobRunState::PermanentFailure, buildError, metadata};
    }

    db::update_export_job_status(job.id, kExportJobStatusRunning, 90, "");

    std::error_code ec;
    fs::path baseDir =
        cfg.limits.uploadsDir.empty() ? fs::temp_directory_path() : fs::path(cfg.limits.uploadsDir);
    fs::create_directories(baseDir, ec);
    fs::path tmp = baseDir / ("export-job-" + job.id + artifact.extension);
    {
      std::ofstream file(tmp, std::ios::binary);
      file.write(artifact.data.data(), static_cast<std::streamsize>(artifact.data.size()));
    }

    const std::string storageKey = exportObjectKey(job, artifact.extension);
    if (!s3->putObject(cfg.minio.bucket, storageKey.c_str(), tmp.string().c_str(), artifact.contentType)) {
      fs::remove(tmp, ec);
      LOG_ERROR("ExportJobWorker: failed to upload artifact job_id=" << job.id);
      return {JobRunState::RetryableFailure, "failed to upload artifact", metadata};
    }
    fs::remove(tmp, ec);

    unsigned ttlSeconds = job.ttl_seconds > 0 ? static_cast<unsigned>(job.ttl_seconds)
                                              : (cfg.limits.exportTtlSeconds ? cfg.limits.exportTtlSeconds : 3600);
    std::string artifactUrl = s3->presignGetUrl(cfg.minio.bucket, storageKey, ttlSeconds);
    db::update_export_job_artifact(job.id, kExportJobStatusSucceeded, 100, artifactUrl, storageKey, "");
    create_notification_for_job(job.id, kJobStatusSucceeded, kJobTypeExport, job.task_id, metadata);
    LOG_INFO("ExportJobWorker: completed job_id=" << job.id << " size=" << artifact.data.size());
    return {JobRunState::Success, "", metadata};
  }

  void export_worker_loop(int index, std::atomic<bool>& stopFlag)
  {
    auto& redis = redis_client::instance();
    const auto& cfg = config::get().redis;
    ensure_export_group(redis, cfg);
    const std::string consumerName = "export-" + std::to_string(index);

    while (!stopFlag.load()) {
      try {
        std::vector<std::pair<std::string, std::string>> request{{cfg.exportStream, ">"}};
        std::vector<RawStream> streams;
        redis.xreadgroup(
            cfg.exportConsumerGroup,
            consumerName,
            request.begin(),
            request.end(),
            std::back_inserter(streams));

        if (streams.empty()) {
          std::this_thread::sleep_for(std::chrono::milliseconds(200));
          continue;
        }

        for (auto& stream : streams) {
          for (auto& entry : stream.second) {
            std::string jobId;
            if (!parseExportJobPayload(entry, jobId)) {
              LOG_ERROR("ExportJobWorker: malformed payload, ack id=" << entry.first);
              redis.xack(cfg.exportStream, cfg.exportConsumerGroup, entry.first);
              redis.xdel(cfg.exportStream, entry.first);
              continue;
            }

            auto job = db::get_export_job(jobId);
            if (!job) {
              LOG_WARN("ExportJobWorker: job not found id=" << jobId);
              redis.xack(cfg.exportStream, cfg.exportConsumerGroup, entry.first);
              redis.xdel(cfg.exportStream, entry.first);
              continue;
            }

            bool success = false;
            const int maxAttempts = 3;
            std::chrono::milliseconds baseDelay(500);
            JobRunResult result;
            for (int attempt = 1; attempt <= maxAttempts; ++attempt) {
              try {
                result = processExportJob(*job);
              }
              catch (const std::exception& ex) {
                LOG_ERROR("ExportJobWorker: processing failed job_id=" << jobId << " error=" << ex.what());
                result = {JobRunState::RetryableFailure, ex.what()};
              }

              if (result.state == JobRunState::Success) {
                success = true;
                break;
              }

              const bool permanent = result.state == JobRunState::PermanentFailure;
              const bool lastAttempt = permanent || attempt == maxAttempts;
              if (lastAttempt) {
                const std::string message = result.message.empty() ? "processing failed" : result.message;
                std::string metadata = result.metadata;
                if (metadata.empty()) {
                  std::ostringstream meta;
                  meta << "{";
                  meta << "\"task_id\":\"" << json_escape(job->task_id) << "\"";
                  if (!job->scene_id.empty()) {
                    meta << ",\"scene_id\":\"" << json_escape(job->scene_id) << "\"";
                  }
                  meta << "}";
                  metadata = meta.str();
                }
                mark_export_job_failed(*job, metadata, message);
                success = false;
                break;
              }

              auto delay = baseDelay * (1 << (attempt - 1));
              LOG_WARN("ExportJobWorker: retrying job_id=" << jobId << " attempt=" << attempt << "/" << maxAttempts
                                                           << " after " << delay.count() << "ms");
              std::this_thread::sleep_for(delay);
            }

            try {
              redis.xack(cfg.exportStream, cfg.exportConsumerGroup, entry.first);
              redis.xdel(cfg.exportStream, entry.first);
            } catch (const std::exception& ex) {
              LOG_ERROR("ExportJobWorker: failed to ack/delete entry: " << ex.what());
            }

            if (!success) {
              LOG_WARN("ExportJobWorker: job_id=" << jobId << " finished with errors");
            }
          }
        }
      }
      catch (const std::exception& ex) {
        if (stopFlag.load()) break;
        LOG_ERROR("ExportJobWorker: redis loop error: " << ex.what());
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
      }
    }
  }
} // namespace

namespace export_job_worker
{
  namespace
  {
    std::vector<std::thread> g_threads;
    std::atomic<bool> g_stop{false};
  }

  void start()
  {
    const int threadCount = config::get().workers.exportThreads;
    if (threadCount <= 0) {
      LOG_INFO("ExportJobWorker: disabled (EXPORT_WORKER_THREADS<=0)");
      return;
    }
    redis_client::init();
    g_stop.store(false);
    g_threads.reserve(threadCount);
    for (int i = 0; i < threadCount; ++i) {
      g_threads.emplace_back(export_worker_loop, i, std::ref(g_stop));
    }
    LOG_INFO("ExportJobWorker: started " << threadCount << " worker thread(s)");
  }

  void shutdown()
  {
    g_stop.store(true);
    for (auto& t : g_threads) {
      if (t.joinable()) {
        t.join();
      }
    }
    g_threads.clear();
    LOG_INFO("ExportJobWorker: stopped");
  }
}
