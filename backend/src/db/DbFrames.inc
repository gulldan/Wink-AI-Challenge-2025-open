  DbFrame append_frame(const DbFrame& frame)
  {
    pqxx::work w(conn());
    LOG_DEBUG("append_frame scene_id=" << frame.scene_id);
    auto r = w.exec_params("select coalesce(max(idx)+1,0) from frames where scene_id=$1", frame.scene_id);
    int insertIdx = r[0][0].is_null() ? 0 : r[0][0].as<int>();
    auto inserted = w.exec_params(
        "insert into frames(id, scene_id, idx, generation_id, title, description, notes, image_url, "
        "previous_image_url, author, metadata) values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11) returning id, scene_id, idx, "
        "generation_id, title, description, notes, image_url, previous_image_url, author, metadata, created_at, "
        "updated_at",
        frame.id, frame.scene_id, insertIdx, frame.generation_id, frame.title, frame.description, frame.notes,
        frame.image_url, frame.previous_image_url, frame.author, frame.metadata);
    w.commit();
    return row_to_frame(inserted[0]);
  }

  DbFrame prepend_frame(const DbFrame& frame)
  {
    pqxx::work w(conn());
    LOG_DEBUG("prepend_frame scene_id=" << frame.scene_id);
    w.exec_params("update frames set idx = idx + 1 where scene_id=$1", frame.scene_id);
    auto inserted = w.exec_params(
        "insert into frames(id, scene_id, idx, generation_id, title, description, notes, image_url, "
        "previous_image_url, author, metadata) values($1,$2,0,$3,$4,$5,$6,$7,$8,$9,$10) returning id, scene_id, idx, "
        "generation_id, title, description, notes, image_url, previous_image_url, author, metadata, created_at, "
        "updated_at",
        frame.id, frame.scene_id, frame.generation_id, frame.title, frame.description, frame.notes, frame.image_url,
        frame.previous_image_url, frame.author, frame.metadata);
    w.commit();
    return row_to_frame(inserted[0]);
  }

  DbFrame insert_frame_after(const DbFrame& frame, const std::string& after_frame_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("insert_frame_after scene_id=" << frame.scene_id << " after=" << after_frame_id);
    auto anchor =
        w.exec_params("select scene_id, idx from frames where id=$1", after_frame_id);
    if (anchor.empty()) {
      w.commit();
      throw std::runtime_error("after_frame_id not found");
    }
    const std::string anchorScene = anchor[0][0].as<std::string>();
    if (anchorScene != frame.scene_id) {
      w.commit();
      throw std::runtime_error("after_frame_id belongs to different scene");
    }
    int anchorIdx = anchor[0][1].as<int>();
    int insertIdx = anchorIdx + 1;
    w.exec_params("update frames set idx = idx + 1 where scene_id=$1 and idx >= $2", frame.scene_id, insertIdx);
    auto inserted = w.exec_params(
        "insert into frames(id, scene_id, idx, generation_id, title, description, notes, image_url, "
        "previous_image_url, author, metadata) values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11) returning id, scene_id, idx, "
        "generation_id, title, description, notes, image_url, previous_image_url, author, metadata, created_at, "
        "updated_at",
        frame.id, frame.scene_id, insertIdx, frame.generation_id, frame.title, frame.description, frame.notes,
        frame.image_url, frame.previous_image_url, frame.author, frame.metadata);
    w.commit();
    return row_to_frame(inserted[0]);
  }

  DbFrame update_frame_meta(const std::string& frame_id, const DbFrame& frame)
  {
    pqxx::work w(conn());
    LOG_DEBUG("update_frame_meta frame_id=" << frame_id);
    auto updated = w.exec_params(
        "update frames set generation_id=$2, title=$3, description=$4, notes=$5, image_url=$6, "
        "previous_image_url=$7, author=$8, metadata=$9, updated_at=now() where id=$1 returning id, scene_id, idx, "
        "generation_id, title, description, notes, image_url, previous_image_url, author, metadata, created_at, "
        "updated_at",
        frame_id, frame.generation_id, frame.title, frame.description, frame.notes, frame.image_url,
        frame.previous_image_url, frame.author, frame.metadata);
    if (updated.empty()) {
      w.commit();
      throw std::runtime_error("frame not found");
    }
    w.commit();
    return row_to_frame(updated[0]);
  }

  std::vector<DbFrame> list_frames(const std::string& scene_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("list_frames scene_id=" << scene_id);
    auto r = w.exec_params("select id, scene_id, idx, generation_id, title, description, notes, image_url, "
                           "previous_image_url, author, metadata, created_at, updated_at from frames where scene_id=$1 "
                           "order by idx asc",
                           scene_id);
    std::vector<DbFrame> frames;
    frames.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(frames),
                   [](const auto& row) { return row_to_frame(row); });
    w.commit();
    return frames;
  }

  std::vector<DbFrame> list_frames_by_ids(const std::vector<std::string>& frame_ids)
  {
    std::vector<DbFrame> frames;
    if (frame_ids.empty())
      return frames;
    pqxx::work w(conn());
    std::ostringstream sql;
    sql << "select id, scene_id, idx, generation_id, title, description, notes, image_url, "
           "previous_image_url, author, metadata, created_at, updated_at from frames where id in (";
    for (std::size_t i = 0; i < frame_ids.size(); ++i) {
      if (i)
        sql << ",";
      sql << w.quote(frame_ids[i]);
    }
    sql << ")";
    auto r = w.exec(sql.str());
    std::unordered_map<std::string, DbFrame> lookup;
    lookup.reserve(r.size());
    for (auto row : r) {
      DbFrame f = row_to_frame(row);
      lookup.emplace(f.id, std::move(f));
    }
    frames.reserve(frame_ids.size());
    for (const auto& id : frame_ids) {
      auto it = lookup.find(id);
      if (it != lookup.end())
        frames.emplace_back(it->second);
    }
    w.commit();
    return frames;
  }

  std::optional<DbFrame> get_frame(const std::string& frame_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("get_frame id=" << frame_id);
    auto r = w.exec_params("select id, scene_id, idx, generation_id, title, description, notes, image_url, "
                           "previous_image_url, author, metadata, created_at, updated_at from frames where id=$1",
                           frame_id);
    if (r.empty()) {
      w.commit();
      return std::nullopt;
    }
    auto frame = row_to_frame(r[0]);
    w.commit();
    return frame;
  }

  bool reorder_frames(const std::string& scene_id, const std::vector<std::string>& frame_ids)
  {
    if (frame_ids.empty())
      return false;
    pqxx::work w(conn());
    LOG_DEBUG("reorder_frames scene_id=" << scene_id << " count=" << frame_ids.size());
    auto existing =
        w.exec_params("select id from frames where scene_id=$1 order by idx asc", scene_id);
    if (existing.size() != frame_ids.size()) {
      w.commit();
      return false;
    }
    std::unordered_set<std::string> expected;
    expected.reserve(existing.size());
    for (const auto& row : existing) {
      expected.insert(row[0].as<std::string>());
    }
    if (!std::all_of(frame_ids.begin(), frame_ids.end(),
                     [&expected](const std::string& id) { return expected.count(id) > 0; })) {
      w.commit();
      return false;
    }
    int idx = 0;
    for (const auto& id : frame_ids) {
      w.exec_params("update frames set idx=$3, updated_at=now() where id=$1 and scene_id=$2", id, scene_id, idx++);
    }
    w.commit();
    return true;
  }

  DbFrameComment create_frame_comment(const DbFrameComment& comment)
  {
    pqxx::work w(conn());
    LOG_DEBUG("create_frame_comment frame_id=" << comment.frame_id);
    auto inserted =
        w.exec_params("insert into frame_comments(id, frame_id, author, message) values($1,$2,$3,$4) "
                      "returning id, frame_id, author, message, created_at, updated_at",
                      comment.id, comment.frame_id, comment.author, comment.message);
    w.commit();
    return row_to_frame_comment(inserted[0]);
  }

  std::vector<DbFrameComment> list_frame_comments(const std::string& frame_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("list_frame_comments frame_id=" << frame_id);
    auto r = w.exec_params("select id, frame_id, author, message, created_at, updated_at from frame_comments "
                           "where frame_id=$1 order by created_at asc",
                           frame_id);
    std::vector<DbFrameComment> comments;
    comments.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(comments),
                   [](const auto& row) { return row_to_frame_comment(row); });
    w.commit();
    return comments;
  }

  bool delete_frame_comment(const std::string& comment_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("delete_frame_comment id=" << comment_id);
    auto res = w.exec_params("delete from frame_comments where id=$1", comment_id);
    auto affected = res.affected_rows();
    w.commit();
    return affected > 0;
  }
