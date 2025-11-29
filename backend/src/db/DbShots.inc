  ShotUpdateResult update_shot_entities(const std::vector<ShotEntitiesUpdate>& updates,
                                        const std::string& default_updated_by)
  {
    ShotUpdateResult result;
    if (updates.empty())
      return result;
    pqxx::work w(conn());
    const std::string fallbackActor = default_updated_by.empty() ? std::string("system") : default_updated_by;
    for (const auto& patch : updates) {
      if (patch.shot_id.empty()) {
        continue;
      }
      const std::string actor = patch.updated_by.empty() ? fallbackActor : patch.updated_by;
      auto r = w.exec_params(
          "update shots set characters=$2, locations=$3, props=$4, tone=$5, visual_style=$6, time_of_day=$7, "
          "shot_duration=$8, entities_version=coalesce(entities_version,0)+1 where id=$1 returning id, scene_id, idx, "
          "description, camera, action, notes, characters, locations, props, tone, visual_style, time_of_day, "
          "shot_duration, entities_version",
          patch.shot_id, serialize_list(patch.characters), serialize_list(patch.locations),
          serialize_list(patch.props), patch.tone, patch.visual_style, patch.time_of_day, patch.shot_duration);
      if (r.empty()) {
        result.missing.emplace_back(patch.shot_id);
        continue;
      }
      DbShot shot;
      shot.id = r[0][0].as<std::string>();
      shot.scene_id = r[0][1].as<std::string>();
      shot.index = static_cast<uint32_t>(r[0][2].as<int>());
      shot.description = r[0][3].as<std::string>();
      shot.camera = field_or_empty(r[0], 4);
      shot.action = field_or_empty(r[0], 5);
      shot.notes = field_or_empty(r[0], 6);
      shot.characters = deserialize_list(field_or_empty(r[0], 7));
      shot.locations = deserialize_list(field_or_empty(r[0], 8));
      shot.props = deserialize_list(field_or_empty(r[0], 9));
      shot.tone = field_or_empty(r[0], 10);
      shot.visual_style = field_or_empty(r[0], 11);
      shot.time_of_day = field_or_empty(r[0], 12);
      shot.shot_duration = r[0][13].is_null() ? 0 : r[0][13].as<int>();
      shot.entities_version = r[0][14].is_null() ? 1 : r[0][14].as<int>();
      w.exec_params("insert into shot_entity_audit(shot_id, scene_id, updated_by, characters, locations, props, tone, "
                    "visual_style, time_of_day, shot_duration, entities_version) "
                    "values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11)",
                    shot.id, shot.scene_id, actor, serialize_list(shot.characters),
                    serialize_list(shot.locations), serialize_list(shot.props), shot.tone, shot.visual_style,
                    shot.time_of_day, shot.shot_duration, shot.entities_version);
      result.updated.emplace_back(std::move(shot));
    }
    w.commit();
    return result;
  }

  void insert_shots(const std::vector<DbShot>& shots)
  {
    if (shots.empty())
      return;
    pqxx::work w(conn());
    for (const auto& shot : shots) {
      LOG_INFO("insert_shot id=" << shot.id << " scene_id=" << shot.scene_id << " idx=" << shot.index
               << " description=" << shot.description.substr(0, 50)
               << " characters=" << shot.characters.size() << " locations=" << shot.locations.size()
               << " props=" << shot.props.size() << " tone=" << shot.tone
               << " visual_style=" << shot.visual_style << " time_of_day=" << shot.time_of_day
               << " shot_duration=" << shot.shot_duration);
      w.exec_params(R"SQL(
        insert into shots(id, scene_id, idx, description, camera, action, notes, characters, locations, props, tone, visual_style, time_of_day, shot_duration, entities_version)
        values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12,$13,$14,$15)
        on conflict(id) do nothing
      )SQL",
                    shot.id,
                    shot.scene_id,
                    int(shot.index),
                    shot.description,
                    shot.camera,
                    shot.action,
                    shot.notes,
                    serialize_list(shot.characters),
                    serialize_list(shot.locations),
                    serialize_list(shot.props),
                    shot.tone,
                    shot.visual_style,
                    shot.time_of_day,
                    shot.shot_duration,
                    shot.entities_version);
    }
    w.commit();
    LOG_INFO("insert_shots: inserted " << shots.size() << " shots");
  }

  std::vector<DbShot> list_shots(const std::string& scene_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("list_shots scene_id=" << scene_id);
    auto r = w.exec_params("select id, scene_id, idx, description, camera, action, notes, characters, locations, props, "
                           "tone, visual_style, time_of_day, shot_duration, entities_version from shots where "
                           "scene_id=$1 order by idx asc",
                           scene_id);
    std::vector<DbShot> v;
    v.reserve(r.size());
    for (auto row : r) {
      DbShot shot;
      shot.id = row[0].as<std::string>();
      shot.scene_id = row[1].as<std::string>();
      shot.index = static_cast<uint32_t>(row[2].as<int>());
      shot.description = row[3].as<std::string>();
      shot.camera = field_or_empty(row, 4);
      shot.action = field_or_empty(row, 5);
      shot.notes = field_or_empty(row, 6);
      shot.characters = deserialize_list(field_or_empty(row, 7));
      shot.locations = deserialize_list(field_or_empty(row, 8));
      shot.props = deserialize_list(field_or_empty(row, 9));
      shot.tone = field_or_empty(row, 10);
      shot.visual_style = field_or_empty(row, 11);
      shot.time_of_day = field_or_empty(row, 12);
      shot.shot_duration = row[13].is_null() ? 0 : row[13].as<int>();
      shot.entities_version = row[14].is_null() ? 1 : row[14].as<int>();
      LOG_INFO("list_shots: loaded shot id=" << shot.id << " idx=" << shot.index 
               << " description=" << shot.description.substr(0, 50)
               << " characters=" << shot.characters.size() << " locations=" << shot.locations.size()
               << " props=" << shot.props.size() << " tone=" << shot.tone
               << " visual_style=" << shot.visual_style << " time_of_day=" << shot.time_of_day
               << " shot_duration=" << shot.shot_duration);
      v.emplace_back(std::move(shot));
    }
    w.commit();
    LOG_INFO("list_shots: returned " << v.size() << " shots for scene_id=" << scene_id);
    return v;
  }

  std::optional<DbShot> get_shot(const std::string& shot_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("get_shot id=" << shot_id);
    auto r = w.exec_params(
        "select id, scene_id, idx, description, camera, action, notes, characters, locations, props, tone, "
        "visual_style, time_of_day, shot_duration, entities_version from shots where id=$1",
        shot_id);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    DbShot shot = row_to_shot(r[0]);
    w.commit();
    return shot;
  }

  DbShot insert_custom_shot(const DbShot& shot, const std::optional<std::string>& afterShotId)
  {
    pqxx::work w(conn());
    int insertIdx = 0;
    if (afterShotId && !afterShotId->empty()) {
      auto r = w.exec_params("select scene_id, idx from shots where id=$1 for update", *afterShotId);
      if (r.empty()) {
        throw std::runtime_error("after_shot_id not found");
      }
      std::string refScene = r[0][0].c_str();
      if (refScene != shot.scene_id) {
        throw std::runtime_error("after_shot_id belongs to other scene");
      }
      insertIdx = r[0][1].as<int>() + 1;
    }
    else {
      auto r = w.exec_params("select coalesce(max(idx)+1, 0) from shots where scene_id=$1", shot.scene_id);
      insertIdx = r[0][0].as<int>();
    }
    w.exec_params("update shots set idx=idx+1 where scene_id=$1 and idx >= $2", shot.scene_id, insertIdx);
    auto r = w.exec_params(
        "insert into shots(id, scene_id, idx, description, camera, action, notes, characters, locations, props, tone, "
        "visual_style, time_of_day, shot_duration, entities_version) values("
        "$1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11,$12,$13,$14,1) "
        "returning id, scene_id, idx, description, camera, action, notes, characters, locations, props, tone, "
        "visual_style, time_of_day, shot_duration, entities_version",
        shot.id, shot.scene_id, insertIdx, shot.description, shot.camera, shot.action, shot.notes,
        serialize_list(shot.characters), serialize_list(shot.locations), serialize_list(shot.props), shot.tone,
        shot.visual_style, shot.time_of_day, shot.shot_duration);
    DbShot inserted = row_to_shot(r[0]);
    w.commit();
    return inserted;
  }

  std::optional<DbShot> update_shot_script(const DbShot& shot)
  {
    pqxx::work w(conn());
    auto r = w.exec_params(
        "update shots set description=$2, camera=$3, action=$4, notes=$5, characters=$6, locations=$7, props=$8, "
        "tone=$9, visual_style=$10, time_of_day=$11, shot_duration=$12, "
        "entities_version=coalesce(entities_version,0)+1 where id=$1 "
        "returning id, scene_id, idx, description, camera, action, notes, characters, locations, props, tone, "
        "visual_style, time_of_day, shot_duration, entities_version",
        shot.id, shot.description, shot.camera, shot.action, shot.notes, serialize_list(shot.characters),
        serialize_list(shot.locations), serialize_list(shot.props), shot.tone, shot.visual_style, shot.time_of_day,
        shot.shot_duration);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    DbShot updated = row_to_shot(r[0]);
    w.commit();
    return updated;
  }

  bool delete_shot(const std::string& shot_id)
  {
    pqxx::work w(conn());
    auto r = w.exec_params("select scene_id, idx from shots where id=$1", shot_id);
    if (r.empty()) {
      w.commit();
      return false;
    }
    std::string sceneId = r[0][0].c_str();
    int shotIndex = r[0][1].as<int>();
    w.exec_params("delete from shots where id=$1", shot_id);
    w.exec_params("update shots set idx=idx-1 where scene_id=$1 and idx > $2", sceneId, shotIndex);
    w.commit();
    return true;
  }
