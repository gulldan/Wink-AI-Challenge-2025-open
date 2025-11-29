  DbGeneration insert_generation(const DbGeneration& g)
  {
    pqxx::work w(conn());
    LOG_DEBUG("insert_generation id=" << g.id << " task_id=" << g.task_id << " scene_id=" << g.scene_id);
    w.exec_params(R"SQL(
      insert into generations(id, task_id, scene_id, quality, image_url, storage_key)
      values($1,$2,$3,$4,$5,$6)
    )SQL",
                  g.id, g.task_id, g.scene_id, g.quality, g.image_url, g.storage_key);
    w.commit();
    return g;
  }

  std::vector<DbGeneration> list_generations(const std::string& task_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("list_generations task_id=" << task_id);
    auto r = w.exec_params("select id, task_id, scene_id, quality, image_url, storage_key from generations "
                           "where task_id=$1 order by id",
                           task_id);
    std::vector<DbGeneration> v;
    v.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(v),
                   [](const auto& row) { return row_to_generation(row); });
    w.commit();
    return v;
  }

  std::optional<DbGeneration> get_generation(const std::string& generation_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("get_generation id=" << generation_id);
    auto r = w.exec_params("select id, task_id, scene_id, quality, image_url, storage_key from generations "
                           "where id=$1",
                           generation_id);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    auto gen = row_to_generation(r[0]);
    w.commit();
    return gen;
  }
