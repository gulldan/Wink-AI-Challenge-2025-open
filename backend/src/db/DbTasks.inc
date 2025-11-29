  void upsert_task(const DbTask& t)
  {
    pqxx::work w(conn());
    LOG_DEBUG("upsert_task id=" << t.id << " status=" << t.status);
    w.exec_params(R"SQL(
      insert into tasks(id, filename, content_type, source_url, status, selected_scene_id, file_hash, file_size)
      values($1,$2,$3,$4,$5,$6,$7,$8)
      on conflict(id) do update set filename=excluded.filename, content_type=excluded.content_type,
        source_url=excluded.source_url, status=excluded.status, selected_scene_id=excluded.selected_scene_id,
        file_hash=excluded.file_hash, file_size=excluded.file_size
    )SQL",
                  t.id, t.filename, t.content_type, t.source_url, t.status, t.selected_scene_id, t.file_hash,
                  static_cast<long long>(t.file_size));
    w.commit();
  }

  std::optional<DbTask> get_task(const std::string& id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("get_task id=" << id);
    auto r = w.exec_params(
        "select id, filename, content_type, source_url, status, selected_scene_id, parse_started_at, "
        "parse_finished_at, parse_duration_ms, parse_page_count, parse_pages_per_min, parse_encoding, file_hash, "
        "file_size, deleted_at, "
        "(select count(*) from scenes where task_id=tasks.id) as scene_count, "
        "(select count(*) from tasks t2 where t2.file_hash = tasks.file_hash and t2.file_hash is not null) "
        "as duplicate_count "
        "from tasks where id=$1",
        id);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    DbTask out = row_to_task(r[0]);
    w.commit();
    return out;
  }

  std::optional<DbTask> find_task_by_hash(const std::string& file_hash)
  {
    if (file_hash.empty())
      return std::nullopt;
    pqxx::work w(conn());
    auto r = w.exec_params(
        "select id, filename, content_type, source_url, status, selected_scene_id, parse_started_at, "
        "parse_finished_at, parse_duration_ms, parse_page_count, parse_pages_per_min, parse_encoding, file_hash, "
        "file_size, deleted_at, "
        "(select count(*) from scenes where task_id=tasks.id) as scene_count, "
        "(select count(*) from tasks t2 where t2.file_hash = tasks.file_hash and t2.file_hash is not null) "
        "as duplicate_count "
        "from tasks where file_hash=$1 and deleted_at is null limit 1",
        file_hash);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    DbTask out = row_to_task(r[0]);
    w.commit();
    return out;
  }

  std::vector<DbTask> list_tasks(std::size_t limit, std::size_t offset, bool onlyParsed)
  {
    pqxx::work w(conn());
    const int effectiveLimit = static_cast<int>(std::clamp<std::size_t>(limit, 1, 200));
    const int effectiveOffset =
        static_cast<int>(std::min<std::size_t>(offset, std::numeric_limits<int>::max()));
    LOG_DEBUG("list_tasks limit=" << effectiveLimit << " offset=" << effectiveOffset
                                  << " onlyParsed=" << onlyParsed);

    pqxx::result r;
    if (onlyParsed) {
      r = w.exec_params("select id, filename, content_type, source_url, status, selected_scene_id, "
                        "parse_started_at, parse_finished_at, parse_duration_ms, parse_page_count, "
                        "parse_pages_per_min, parse_encoding, file_hash, file_size, deleted_at, "
                        "(select count(*) from scenes where task_id=tasks.id) as scene_count, "
                        "(select count(*) from tasks t2 where t2.file_hash = tasks.file_hash and t2.file_hash is not null) "
                        "as duplicate_count "
                        "from tasks where status >= $3 and deleted_at is null order by id desc limit $1 offset $2",
                        effectiveLimit, effectiveOffset, 2);
    }
    else {
      r = w.exec_params("select id, filename, content_type, source_url, status, selected_scene_id, "
                        "parse_started_at, parse_finished_at, parse_duration_ms, parse_page_count, "
                        "parse_pages_per_min, parse_encoding, file_hash, file_size, deleted_at, "
                        "(select count(*) from scenes where task_id=tasks.id) as scene_count, "
                        "(select count(*) from tasks t2 where t2.file_hash = tasks.file_hash and t2.file_hash is not null) "
                        "as duplicate_count "
                        "from tasks where deleted_at is null order by id desc limit $1 offset $2",
                        effectiveLimit, effectiveOffset);
    }

    std::vector<DbTask> tasks;
    tasks.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(tasks),
                   [](const auto& row) { return row_to_task(row); });
    w.commit();
    return tasks;
  }

  std::vector<DbTask> list_deleted_tasks_with_storage()
  {
    pqxx::work w(conn());
    auto r = w.exec("select id, filename, content_type, source_url, status, selected_scene_id, "
                    "parse_started_at, parse_finished_at, parse_duration_ms, parse_page_count, "
                    "parse_pages_per_min, parse_encoding, file_hash, file_size, deleted_at, "
                    "(select count(*) from scenes where task_id=tasks.id) as scene_count, "
                    "(select count(*) from tasks t2 where t2.file_hash = tasks.file_hash "
                    "and t2.file_hash is not null) as duplicate_count "
                    "from tasks where deleted_at is not null and coalesce(source_url,'') <> ''");
    std::vector<DbTask> tasks;
    tasks.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(tasks),
                   [](const auto& row) { return row_to_task(row); });
    w.commit();
    return tasks;
  }

  void set_task_status(const std::string& id, int status)
  {
    pqxx::work w(conn());
    LOG_DEBUG("set_task_status id=" << id << " status=" << status);
    w.exec_params("update tasks set status=$2 where id=$1", id, status);
    w.commit();
  }

  void set_selected_scene(const std::string& task_id, const std::string& scene_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("set_selected_scene task_id=" << task_id << " scene_id=" << scene_id);
    w.exec_params("update tasks set selected_scene_id=$2 where id=$1", task_id, scene_id);
    w.commit();
  }

  void mark_task_deleted(const std::string& task_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("mark_task_deleted task_id=" << task_id);
    w.exec_params("update tasks set deleted_at=now() where id=$1 and deleted_at is null", task_id);
    w.commit();
  }

  void clear_task_source(const std::string& task_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("clear_task_source task_id=" << task_id);
    w.exec_params("update tasks set source_url='', content_type='' where id=$1", task_id);
    w.commit();
  }

  void set_parse_started_at(const std::string& task_id, long long started_at_ms)
  {
    pqxx::work w(conn());
    LOG_DEBUG("set_parse_started_at task_id=" << task_id << " started_at_ms=" << started_at_ms);
    w.exec_params("update tasks set parse_started_at=$2 where id=$1", task_id, started_at_ms);
    w.commit();
  }

  void set_parse_stats(const std::string& task_id, long long finished_at_ms, int duration_ms,
                       int page_count, double pages_per_min, const std::string& encoding)
  {
    pqxx::work w(conn());
    LOG_DEBUG("set_parse_stats task_id=" << task_id << " finished_at_ms=" << finished_at_ms
                                         << " duration_ms=" << duration_ms
                                         << " page_count=" << page_count
                                         << " ppm=" << pages_per_min << " encoding=" << encoding);
    w.exec_params("update tasks set parse_finished_at=$2, parse_duration_ms=$3, parse_page_count=$4, "
                  "parse_pages_per_min=$5, parse_encoding=$6 where id=$1",
                  task_id, finished_at_ms, duration_ms, page_count, pages_per_min, encoding);
    w.commit();
  }

  void delete_task_content(const std::string& task_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("delete_task_content task_id=" << task_id);
    w.exec_params("delete from jobs where task_id=$1", task_id);
    w.exec_params("delete from export_jobs where task_id=$1", task_id);
    w.exec_params("delete from frame_jobs where task_id=$1", task_id);
    w.exec_params("delete from generations where task_id=$1", task_id);
    w.exec_params("delete from shots where scene_id in (select id from scenes where task_id=$1)", task_id);
    w.exec_params("delete from scenes where task_id=$1", task_id);
    w.commit();
  }
