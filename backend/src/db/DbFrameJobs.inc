  std::vector<DbFrameJob> list_frame_jobs_for_task(const std::string& task_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("list_frame_jobs_for_task task_id=" << task_id);
    auto r = w.exec_params("select id, job_type, status, progress, task_id, scene_id, generation_id, frame_id, author, "
                           "request_payload, result_url, artifact_storage_key, error, created_at, updated_at "
                           "from frame_jobs where task_id=$1",
                           task_id);
    std::vector<DbFrameJob> jobs;
    jobs.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(jobs),
                   [](const auto& row) { return row_to_frame_job(row); });
    w.commit();
    return jobs;
  }

  DbFrameJob insert_frame_job(const DbFrameJob& job)
  {
    pqxx::work w(conn());
    LOG_DEBUG("insert_frame_job id=" << job.id << " type=" << job.job_type);
    auto r = w.exec_params(
        "insert into frame_jobs(id, job_type, status, progress, task_id, scene_id, generation_id, frame_id, author, "
        "request_payload, result_url, artifact_storage_key, error) "
        "values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12,$13) returning id, job_type, status, progress, task_id, "
        "scene_id, generation_id, frame_id, author, request_payload, result_url, artifact_storage_key, error, "
        "created_at, updated_at",
        job.id, job.job_type, job.status, job.progress, job.task_id, job.scene_id, job.generation_id, job.frame_id,
        job.author, job.request_payload, job.result_url, job.artifact_storage_key, job.error);
    w.commit();
    return row_to_frame_job(r[0]);
  }

  std::optional<DbFrameJob> get_frame_job(const std::string& id)
  {
    pqxx::work w(conn());
    auto r = w.exec_params(
        "select id, job_type, status, progress, task_id, scene_id, generation_id, frame_id, author, request_payload, "
        "result_url, artifact_storage_key, error, created_at, updated_at from frame_jobs where id=$1",
        id);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    auto job = row_to_frame_job(r[0]);
    w.commit();
    return job;
  }

  std::vector<DbFrameJob> list_frame_jobs(std::size_t limit, std::size_t offset,
                                          const std::optional<std::string>& task_id,
                                          const std::optional<std::string>& scene_id,
                                          const std::optional<std::string>& generation_id,
                                          const std::optional<int>& job_type,
                                          const std::optional<int>& status)
  {
    pqxx::work w(conn());
    const int effectiveLimit = clamp_limit(limit, 50);
    const int effectiveOffset = clamp_offset(offset);
    std::ostringstream query;
    query << "select id, job_type, status, progress, task_id, scene_id, generation_id, frame_id, author, "
             "request_payload, result_url, artifact_storage_key, error, created_at, updated_at from frame_jobs where true";
    if (task_id)
      query << " and task_id=" << w.quote(*task_id);
    if (scene_id)
      query << " and scene_id=" << w.quote(*scene_id);
    if (generation_id)
      query << " and generation_id=" << w.quote(*generation_id);
    if (job_type)
      query << " and job_type=" << *job_type;
    if (status)
      query << " and status=" << *status;
    query << " order by created_at desc limit " << effectiveLimit << " offset " << effectiveOffset;
    auto r = w.exec(query.str());
    std::vector<DbFrameJob> jobs;
    jobs.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(jobs),
                   [](const auto& row) { return row_to_frame_job(row); });
    w.commit();
    return jobs;
  }

  std::vector<DbFrameJob> list_frame_jobs_by_status(const std::vector<int>& statuses, std::size_t limit)
  {
    std::vector<DbFrameJob> jobs;
    if (statuses.empty())
      return jobs;
    pqxx::work w(conn());
    const int effectiveLimit = clamp_limit(limit, 50);
    std::ostringstream query;
    query << "select id, job_type, status, progress, task_id, scene_id, generation_id, frame_id, author, "
             "request_payload, result_url, artifact_storage_key, error, created_at, updated_at "
             "from frame_jobs where status in (";
    for (std::size_t i = 0; i < statuses.size(); ++i) {
      if (i)
        query << ",";
      query << statuses[i];
    }
    query << ") order by created_at asc limit " << effectiveLimit;
    auto r = w.exec(query.str());
    jobs.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(jobs),
                   [](const auto& row) { return row_to_frame_job(row); });
    w.commit();
    return jobs;
  }

  void update_frame_job_status(const std::string& id, int status, int progress, const std::string& error,
                               const std::optional<std::string>& result_url)
  {
    pqxx::work w(conn());
    LOG_DEBUG("update_frame_job_status id=" << id << " status=" << status << " progress=" << progress);
    if (result_url) {
      w.exec_params("update frame_jobs set status=$2, progress=$3, error=$4, result_url=$5, updated_at=now() "
                    "where id=$1",
                    id, status, progress, error, *result_url);
    }
    else {
      w.exec_params("update frame_jobs set status=$2, progress=$3, error=$4, updated_at=now() where id=$1", id, status,
                    progress, error);
    }
    w.commit();
  }

  DbFrameJobEvent insert_frame_job_event(const DbFrameJobEvent& event)
  {
    pqxx::work w(conn());
    LOG_DEBUG("insert_frame_job_event job_id=" << event.job_id);
    auto r = w.exec_params("insert into frame_job_events(id, job_id, status, progress, message) values($1,$2,$3,$4,$5) "
                           "returning id, job_id, status, progress, message, created_at",
                           event.id, event.job_id, event.status, event.progress, event.message);
    w.commit();
    return row_to_frame_job_event(r[0]);
  }

  std::vector<DbFrameJobEvent> list_frame_job_events(const std::string& job_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("list_frame_job_events job_id=" << job_id);
    auto r = w.exec_params(
        "select id, job_id, status, progress, message, created_at from frame_job_events where job_id=$1 "
        "order by created_at asc",
        job_id);
    std::vector<DbFrameJobEvent> events;
    events.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(events),
                   [](const auto& row) { return row_to_frame_job_event(row); });
    w.commit();
    return events;
  }
