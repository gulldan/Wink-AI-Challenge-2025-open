  uint32_t count_scenes(const std::string& task_id)
  {
    pqxx::work w(conn());
    auto r = w.exec_params("select count(*) from scenes where task_id=$1", task_id);
    uint32_t result = r.empty() ? 0 : r[0][0].as<uint32_t>();
    w.commit();
    return result;
  }

  std::optional<DbScene> update_scene_entities(const std::string& scene_id,
                                               const std::vector<std::string>& characters,
                                               const std::vector<std::string>& locations,
                                               const std::vector<std::string>& props,
                                               const std::string& tone,
                                               const std::string& visual_style,
                                               const std::string& time_of_day,
                                               const std::string& updated_by)
  {
    pqxx::work w(conn());
    LOG_DEBUG("update_scene_entities scene_id=" << scene_id);
    const std::string actor = updated_by.empty() ? std::string("system") : updated_by;
    auto r = w.exec_params(
        "update scenes set characters=$2, locations=$3, props=$4, tone=$5, visual_style=$6, time_of_day=$7, "
        "entities_version=coalesce(entities_version,0)+1 where id=$1 returning id, task_id, idx, title, txt, quality, "
        "characters, locations, props, tone, visual_style, time_of_day, entities_version",
        scene_id, serialize_list(characters), serialize_list(locations), serialize_list(props), tone, visual_style,
        time_of_day);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    DbScene scene;
    scene.id = r[0][0].as<std::string>();
    scene.task_id = r[0][1].as<std::string>();
    scene.index = static_cast<uint32_t>(r[0][2].as<int>());
    scene.title = r[0][3].as<std::string>();
    scene.text = r[0][4].as<std::string>();
    scene.quality = r[0][5].as<int>();
    scene.characters = deserialize_list(field_or_empty(r[0], 6));
    scene.locations = deserialize_list(field_or_empty(r[0], 7));
    scene.props = deserialize_list(field_or_empty(r[0], 8));
    scene.tone = field_or_empty(r[0], 9);
    scene.visual_style = field_or_empty(r[0], 10);
    scene.time_of_day = field_or_empty(r[0], 11);
    scene.entities_version = r[0][12].is_null() ? 1 : r[0][12].as<int>();
    w.exec_params("insert into scene_entity_audit(scene_id, updated_by, characters, locations, props, tone, "
                  "visual_style, time_of_day, entities_version) values($1,$2,$3,$4,$5,$6,$7,$8,$9)",
                  scene.id, actor, serialize_list(scene.characters), serialize_list(scene.locations),
                  serialize_list(scene.props), scene.tone, scene.visual_style, scene.time_of_day,
                  scene.entities_version);
    w.commit();
    return scene;
  }

  void insert_shot_audit(const DbShot& shot, const std::string& updated_by)
  {
    pqxx::work w(conn());
    const std::string actor = updated_by.empty() ? std::string("system") : updated_by;
    w.exec_params("insert into shot_entity_audit(shot_id, scene_id, updated_by, characters, locations, props, tone, "
                  "visual_style, time_of_day, shot_duration, entities_version) "
                  "values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11)",
                  shot.id, shot.scene_id, actor, serialize_list(shot.characters),
                  serialize_list(shot.locations), serialize_list(shot.props), shot.tone, shot.visual_style,
                  shot.time_of_day, shot.shot_duration, shot.entities_version);
    w.commit();
  }

  std::vector<SceneAuditEvent> list_scene_audit(const std::string& scene_id, std::size_t limit,
                                                std::size_t offset)
  {
    pqxx::work w(conn());
    const int effectiveLimit = clamp_limit(limit, 50);
    const int effectiveOffset = clamp_offset(offset);
    auto r = w.exec_params("select id, scene_id, updated_by, updated_at, characters, locations, props, tone, "
                           "visual_style, time_of_day, entities_version from scene_entity_audit "
                           "where scene_id=$1 order by updated_at desc limit $2 offset $3",
                           scene_id, effectiveLimit, effectiveOffset);
    std::vector<SceneAuditEvent> events;
    events.reserve(r.size());
    for (auto row : r) {
      SceneAuditEvent event;
      event.id = row[0].as<std::string>();
      event.scene_id = row[1].as<std::string>();
      event.updated_by = field_or_empty(row, 2);
      event.updated_at = field_or_empty(row, 3);
      event.characters = deserialize_list(field_or_empty(row, 4));
      event.locations = deserialize_list(field_or_empty(row, 5));
      event.props = deserialize_list(field_or_empty(row, 6));
      event.tone = field_or_empty(row, 7);
      event.visual_style = field_or_empty(row, 8);
      event.time_of_day = field_or_empty(row, 9);
      event.entities_version = row[10].is_null() ? 1 : row[10].as<int>();
      events.emplace_back(std::move(event));
    }
    w.commit();
    return events;
  }

  std::vector<ShotAuditEvent> list_shot_audit(const std::string& shot_id, std::size_t limit, std::size_t offset)
  {
    pqxx::work w(conn());
    const int effectiveLimit = clamp_limit(limit, 50);
    const int effectiveOffset = clamp_offset(offset);
    auto r = w.exec_params("select id, shot_id, scene_id, updated_by, updated_at, characters, locations, props, tone, "
                           "visual_style, time_of_day, shot_duration, entities_version "
                           "from shot_entity_audit where shot_id=$1 order by updated_at desc limit $2 offset $3",
                           shot_id, effectiveLimit, effectiveOffset);
    std::vector<ShotAuditEvent> events;
    events.reserve(r.size());
    for (auto row : r) {
      ShotAuditEvent event;
      event.id = row[0].as<std::string>();
      event.shot_id = row[1].as<std::string>();
      event.scene_id = row[2].as<std::string>();
      event.updated_by = field_or_empty(row, 3);
      event.updated_at = field_or_empty(row, 4);
      event.characters = deserialize_list(field_or_empty(row, 5));
      event.locations = deserialize_list(field_or_empty(row, 6));
      event.props = deserialize_list(field_or_empty(row, 7));
      event.tone = field_or_empty(row, 8);
      event.visual_style = field_or_empty(row, 9);
      event.time_of_day = field_or_empty(row, 10);
      event.shot_duration = row[11].is_null() ? 0 : row[11].as<int>();
      event.entities_version = row[12].is_null() ? 1 : row[12].as<int>();
      events.emplace_back(std::move(event));
    }
    w.commit();
    return events;
  }

  void insert_scenes(const std::vector<DbScene>& scenes)
  {
    if (scenes.empty())
      return;
    pqxx::work w(conn());
    for (const auto& s : scenes) {
      LOG_DEBUG("insert_scene id=" << s.id << " task_id=" << s.task_id << " idx=" << s.index);
      w.exec_params(R"SQL(
        insert into scenes(id, task_id, idx, title, txt, quality, characters, locations, props, tone, visual_style, time_of_day, entities_version)
        values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12,$13)
        on conflict(id) do nothing
      )SQL",
                    s.id,
                    s.task_id,
                    int(s.index),
                    s.title,
                    s.text,
                    s.quality,
                    serialize_list(s.characters),
                    serialize_list(s.locations),
                    serialize_list(s.props),
                    s.tone,
                    s.visual_style,
                    s.time_of_day,
                    s.entities_version);
    }
    w.commit();
  }

  std::vector<DbScene> list_scenes(const std::string& task_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("list_scenes task_id=" << task_id);
    auto r = w.exec_params(
        "select id, task_id, idx, title, txt, quality, characters, locations, props, tone, visual_style, time_of_day, "
        "entities_version from scenes where task_id=$1 order by idx asc",
        task_id);
    std::vector<DbScene> v;
    v.reserve(r.size());
    for (auto row : r) {
      DbScene scene;
      scene.id = row[0].as<std::string>();
      scene.task_id = row[1].as<std::string>();
      scene.index = static_cast<uint32_t>(row[2].as<int>());
      scene.title = row[3].as<std::string>();
      scene.text = row[4].as<std::string>();
      scene.quality = row[5].as<int>();
      scene.characters = deserialize_list(field_or_empty(row, 6));
      scene.locations = deserialize_list(field_or_empty(row, 7));
      scene.props = deserialize_list(field_or_empty(row, 8));
      scene.tone = field_or_empty(row, 9);
      scene.visual_style = field_or_empty(row, 10);
      scene.time_of_day = field_or_empty(row, 11);
      scene.entities_version = row[12].is_null() ? 1 : row[12].as<int>();
      v.emplace_back(std::move(scene));
    }
    w.commit();
    return v;
  }

  std::optional<DbScene> get_scene(const std::string& scene_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("get_scene id=" << scene_id);
    auto r = w.exec_params(
        "select id, task_id, idx, title, txt, quality, characters, locations, props, tone, visual_style, time_of_day, "
        "entities_version from scenes where id=$1",
        scene_id);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    auto scene = row_to_scene(r[0]);
    w.commit();
    return scene;
  }

  std::optional<DbScene> set_scene_quality(const std::string& task_id, const std::string& scene_id,
                                           int quality)
  {
    pqxx::work w(conn());
    LOG_DEBUG("set_scene_quality task_id=" << task_id << " scene_id=" << scene_id << " quality=" << quality);
    auto r = w.exec_params("update scenes set quality=$3 where id=$2 and task_id=$1 returning id, task_id, "
                           "idx, title, txt, quality, characters, locations, props, tone, visual_style, time_of_day, "
                           "entities_version",
                           task_id, scene_id, quality);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    DbScene out;
    out.id = r[0][0].as<std::string>();
    out.task_id = r[0][1].as<std::string>();
    out.index = static_cast<uint32_t>(r[0][2].as<int>());
    out.title = r[0][3].as<std::string>();
    out.text = r[0][4].as<std::string>();
    out.quality = r[0][5].as<int>();
    out.characters = deserialize_list(field_or_empty(r[0], 6));
    out.locations = deserialize_list(field_or_empty(r[0], 7));
    out.props = deserialize_list(field_or_empty(r[0], 8));
    out.tone = field_or_empty(r[0], 9);
    out.visual_style = field_or_empty(r[0], 10);
    out.time_of_day = field_or_empty(r[0], 11);
    out.entities_version = r[0][12].is_null() ? 1 : r[0][12].as<int>();
    w.commit();
    return out;
  }
