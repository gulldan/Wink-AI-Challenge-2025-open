  DbJob insert_job(const DbJob& job)
  {
    pqxx::work w(conn());
    LOG_DEBUG("insert_job id=" << job.id << " task_id=" << job.task_id << " type=" << job.job_type);
    auto r = w.exec_params(
        "insert into jobs(id, task_id, job_type, status, progress, error, result_url, metadata) "
        "values($1,$2,$3,$4,$5,$6,$7,$8) returning id, task_id, job_type, status, progress, error, result_url, metadata, "
        "created_at, updated_at",
        job.id, job.task_id, job.job_type, job.status, job.progress, job.error, job.result_url, job.metadata);
    w.commit();
    return row_to_job(r[0]);
  }

  std::optional<DbJob> get_job(const std::string& id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("get_job id=" << id);
    auto r = w.exec_params("select id, task_id, job_type, status, progress, error, result_url, metadata, created_at, "
                           "updated_at from jobs where id=$1",
                           id);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    DbJob job = row_to_job(r[0]);
    w.commit();
    return job;
  }

  std::vector<DbJob> list_jobs(std::size_t limit, std::size_t offset, const std::optional<std::string>& task_id,
                               const std::optional<int>& job_type)
  {
    pqxx::work w(conn());
    const int effectiveLimit = clamp_limit(limit, 50);
    const int effectiveOffset = clamp_offset(offset);
    LOG_DEBUG("list_jobs limit=" << effectiveLimit << " offset=" << effectiveOffset << " task_filter="
                                 << (task_id ? *task_id : "none") << " type_filter="
                                 << (job_type ? std::to_string(*job_type) : "none"));
    pqxx::result r;
    if (task_id && job_type) {
      r = w.exec_params("select id, task_id, job_type, status, progress, error, result_url, metadata, created_at, "
                        "updated_at from jobs where task_id=$1 and job_type=$2 order by created_at desc limit $3 offset $4",
                        *task_id, *job_type, effectiveLimit, effectiveOffset);
    }
    else if (task_id) {
      r = w.exec_params("select id, task_id, job_type, status, progress, error, result_url, metadata, created_at, "
                        "updated_at from jobs where task_id=$1 order by created_at desc limit $2 offset $3",
                        *task_id, effectiveLimit, effectiveOffset);
    }
    else if (job_type) {
      r = w.exec_params("select id, task_id, job_type, status, progress, error, result_url, metadata, created_at, "
                        "updated_at from jobs where job_type=$1 order by created_at desc limit $2 offset $3",
                        *job_type, effectiveLimit, effectiveOffset);
    }
    else {
      r = w.exec_params("select id, task_id, job_type, status, progress, error, result_url, metadata, created_at, "
                        "updated_at from jobs order by created_at desc limit $1 offset $2",
                        effectiveLimit, effectiveOffset);
    }
    std::vector<DbJob> jobs;
    jobs.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(jobs),
                   [](const auto& row) { return row_to_job(row); });
    w.commit();
    return jobs;
  }

  void update_job_status(const std::string& id, int status, int progress, const std::string& error,
                         const std::string& result_url)
  {
    pqxx::work w(conn());
    const int clampedProgress = std::clamp(progress, 0, 100);
    LOG_DEBUG("update_job_status id=" << id << " status=" << status << " progress=" << clampedProgress);
    w.exec_params("update jobs set status=$2, progress=$3, error=$4, result_url=$5, updated_at=now() where id=$1", id,
                  status, clampedProgress, error, result_url);
    w.commit();
  }

  bool has_active_job_for_scene(const std::string& scene_id, int job_type)
  {
    pqxx::work w(conn());
    LOG_DEBUG("has_active_job_for_scene scene_id=" << scene_id << " job_type=" << job_type);
    // Check for jobs with status pending (1) or running (2) that have scene_id in metadata JSON
    auto r = w.exec_params1(
        "select count(*) from jobs where job_type=$1 and status in (1,2) and metadata::text like $2",
        job_type, "%" + scene_id + "%");
    int count = r[0].as<int>();
    w.commit();
    LOG_DEBUG("has_active_job_for_scene found " << count << " active jobs");
    return count > 0;
  }
