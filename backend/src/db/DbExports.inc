  std::vector<DbExportJob> list_export_jobs_for_task(const std::string& task_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("list_export_jobs_for_task task_id=" << task_id);
    auto r = w.exec_params(
        "select id, task_id, scene_id, frame_ids, format, scope, quality, status, progress, artifact_url, "
        "artifact_storage_key, error, ttl_seconds, created_at, updated_at, expires_at, "
        "extract(epoch from expires_at)::bigint as expires_epoch from export_jobs where task_id=$1",
        task_id);
    std::vector<DbExportJob> jobs;
    jobs.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(jobs),
                   [](const auto& row) { return row_to_export_job(row); });
    w.commit();
    return jobs;
  }

  DbExportJob insert_export_job(const DbExportJob& job)
  {
    pqxx::work w(conn());
    const std::string frames = serialize_list(job.frame_ids);
    const char* sceneParam = job.scene_id.empty() ? nullptr : job.scene_id.c_str();
    LOG_DEBUG("insert_export_job id=" << job.id << " task_id=" << job.task_id);
    auto r = w.exec_params(
        "insert into export_jobs(id, task_id, scene_id, frame_ids, format, scope, quality, status, progress, "
        "artifact_url, artifact_storage_key, error, ttl_seconds, expires_at) "
        "values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12,$13, now() + make_interval(secs => $14::double precision)) "
        "returning id, task_id, scene_id, frame_ids, format, scope, quality, status, progress, artifact_url, "
        "artifact_storage_key, error, ttl_seconds, created_at, updated_at, expires_at, "
        "extract(epoch from expires_at)::bigint as expires_epoch",
        job.id, job.task_id, sceneParam, frames, job.format,
        job.scope, job.quality, job.status, job.progress, job.artifact_url, job.artifact_storage_key, job.error,
        job.ttl_seconds, job.ttl_seconds);
    w.commit();
    return row_to_export_job(r[0]);
  }

  std::optional<DbExportJob> get_export_job(const std::string& id)
  {
    pqxx::work w(conn());
    auto r = w.exec_params(
        "select id, task_id, scene_id, frame_ids, format, scope, quality, status, progress, artifact_url, "
        "artifact_storage_key, error, ttl_seconds, created_at, updated_at, expires_at, "
        "extract(epoch from expires_at)::bigint as expires_epoch from export_jobs where id=$1",
        id);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    DbExportJob job = row_to_export_job(r[0]);
    w.commit();
    return job;
  }

  std::vector<DbExportJob> list_export_jobs(std::size_t limit, std::size_t offset,
                                            const std::optional<std::string>& task_id,
                                            const std::optional<std::string>& scene_id,
                                            const std::optional<int>& format,
                                            const std::optional<int>& scope,
                                            const std::optional<int>& status)
  {
    pqxx::work w(conn());
    const int effectiveLimit = clamp_limit(limit, 50);
    const int effectiveOffset = clamp_offset(offset);
    std::ostringstream query;
    query << "select id, task_id, scene_id, frame_ids, format, scope, quality, status, progress, artifact_url, "
             "artifact_storage_key, error, ttl_seconds, created_at, updated_at, expires_at, "
             "extract(epoch from expires_at)::bigint as expires_epoch from export_jobs where true";
    if (task_id)
      query << " and task_id=" << w.quote(*task_id);
    if (scene_id)
      query << " and scene_id=" << w.quote(*scene_id);
    if (format)
      query << " and format=" << *format;
    if (scope)
      query << " and scope=" << *scope;
    if (status)
      query << " and status=" << *status;
    query << " order by created_at desc limit " << effectiveLimit << " offset " << effectiveOffset;
    auto r = w.exec(query.str());
    std::vector<DbExportJob> jobs;
    jobs.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(jobs),
                   [](const auto& row) { return row_to_export_job(row); });
    w.commit();
    return jobs;
  }

  DbExportJob update_export_job_status(const std::string& id, int status, int progress, const std::string& error)
  {
    pqxx::work w(conn());
    auto r = w.exec_params(
        "update export_jobs set status=$2, progress=$3, error=$4, updated_at=now() where id=$1 returning id, task_id, "
        "scene_id, frame_ids, format, scope, quality, status, progress, artifact_url, artifact_storage_key, error, "
        "ttl_seconds, created_at, updated_at, expires_at, extract(epoch from expires_at)::bigint as expires_epoch",
        id, status, progress, error);
    if (r.empty()) {
      w.commit();
      throw std::runtime_error("export job not found");
    }
    auto job = row_to_export_job(r[0]);
    w.commit();
    return job;
  }

  DbExportJob update_export_job_artifact(const std::string& id, int status, int progress,
                                         const std::string& artifact_url, const std::string& artifact_storage_key,
                                         const std::string& error)
  {
    pqxx::work w(conn());
    auto r = w.exec_params(
        "update export_jobs set status=$2, progress=$3, artifact_url=$4, artifact_storage_key=$5, error=$6, "
        "updated_at=now() where id=$1 returning id, task_id, scene_id, frame_ids, format, scope, quality, status, "
        "progress, artifact_url, artifact_storage_key, error, ttl_seconds, created_at, updated_at, expires_at, "
        "extract(epoch from expires_at)::bigint as expires_epoch",
        id, status, progress, artifact_url, artifact_storage_key, error);
    if (r.empty()) {
      w.commit();
      throw std::runtime_error("export job not found");
    }
    auto job = row_to_export_job(r[0]);
    w.commit();
    return job;
  }

  int count_active_export_jobs()
  {
    pqxx::work w(conn());
    auto r = w.exec1("select count(*) from export_jobs where status in (1,2)");
    int count = r[0].as<int>();
    w.commit();
    return count;
  }

  std::vector<DbExportJob> list_expired_export_jobs(std::size_t limit)
  {
    pqxx::work w(conn());
    const int effectiveLimit = clamp_limit(limit, 50);
    auto r = w.exec_params(
        "select id, task_id, scene_id, frame_ids, format, scope, quality, status, progress, artifact_url, "
        "artifact_storage_key, error, ttl_seconds, created_at, updated_at, expires_at, "
        "extract(epoch from expires_at)::bigint as expires_epoch from export_jobs "
        "where expires_at <= now() and status <> 5 order by expires_at asc limit $1",
        effectiveLimit);
    std::vector<DbExportJob> jobs;
    jobs.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(jobs),
                   [](const auto& row) { return row_to_export_job(row); });
    w.commit();
    return jobs;
  }

  DbExportJob mark_export_job_expired(const std::string& id)
  {
    pqxx::work w(conn());
    auto r = w.exec_params(
        "update export_jobs set status=5, progress=100, artifact_url=null, artifact_storage_key=null, error='expired', "
        "updated_at=now() where id=$1 returning id, task_id, scene_id, frame_ids, format, scope, quality, status, "
        "progress, artifact_url, artifact_storage_key, error, ttl_seconds, created_at, updated_at, expires_at, "
        "extract(epoch from expires_at)::bigint as expires_epoch",
        id);
    if (r.empty()) {
      w.commit();
      throw std::runtime_error("export job not found");
    }
    auto job = row_to_export_job(r[0]);
    w.commit();
    return job;
  }

  void delete_export_job(const std::string& id)
  {
    pqxx::work w(conn());
    w.exec_params("delete from export_jobs where id=$1", id);
    w.commit();
  }
