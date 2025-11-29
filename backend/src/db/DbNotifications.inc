  DbNotification insert_notification(const DbNotification& notification)
  {
    pqxx::work w(conn());
    LOG_DEBUG("insert_notification id=" << notification.id << " type=" << notification.type);
    // If created_at is empty, use DEFAULT NOW() from database
    if (notification.created_at.empty()) {
      auto r = w.exec_params(
          "insert into notifications(id, user_id, type, title, message, read_at, related_job_id, related_task_id, "
          "related_scene_id, metadata) "
          "values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10) "
          "returning id, user_id, type, title, message, read_at, related_job_id, related_task_id, related_scene_id, "
          "metadata, created_at",
          notification.id,
          notification.user_id.empty() ? std::nullopt : std::optional<std::string>(notification.user_id),
          notification.type, notification.title,
          notification.message.empty() ? std::nullopt : std::optional<std::string>(notification.message),
          notification.read_at.empty() ? std::nullopt : std::optional<std::string>(notification.read_at),
          notification.related_job_id.empty() ? std::nullopt : std::optional<std::string>(notification.related_job_id),
          notification.related_task_id.empty() ? std::nullopt : std::optional<std::string>(notification.related_task_id),
          notification.related_scene_id.empty() ? std::nullopt : std::optional<std::string>(notification.related_scene_id),
          notification.metadata.empty() ? std::nullopt : std::optional<std::string>(notification.metadata));
      w.commit();
      return row_to_notification(r[0]);
    } else {
      auto r = w.exec_params(
          "insert into notifications(id, user_id, type, title, message, read_at, related_job_id, related_task_id, "
          "related_scene_id, metadata, created_at) "
          "values($1,$2,$3,$4,$5,$6,$7,$8,$9,$10,$11) "
          "returning id, user_id, type, title, message, read_at, related_job_id, related_task_id, related_scene_id, "
          "metadata, created_at",
          notification.id,
          notification.user_id.empty() ? std::nullopt : std::optional<std::string>(notification.user_id),
          notification.type, notification.title,
          notification.message.empty() ? std::nullopt : std::optional<std::string>(notification.message),
          notification.read_at.empty() ? std::nullopt : std::optional<std::string>(notification.read_at),
          notification.related_job_id.empty() ? std::nullopt : std::optional<std::string>(notification.related_job_id),
          notification.related_task_id.empty() ? std::nullopt : std::optional<std::string>(notification.related_task_id),
          notification.related_scene_id.empty() ? std::nullopt : std::optional<std::string>(notification.related_scene_id),
          notification.metadata.empty() ? std::nullopt : std::optional<std::string>(notification.metadata),
          notification.created_at);
      w.commit();
      return row_to_notification(r[0]);
    }
  }

  std::vector<DbNotification> list_notifications(std::size_t limit, std::size_t offset,
                                                  const std::optional<std::string>& user_id, bool unread_only)
  {
    pqxx::work w(conn());
    const int effectiveLimit = clamp_limit(limit, 100);
    const int effectiveOffset = clamp_offset(offset);
    LOG_DEBUG("list_notifications limit=" << effectiveLimit << " offset=" << effectiveOffset
                                          << " user_id=" << (user_id ? *user_id : "none")
                                          << " unread_only=" << unread_only);

    pqxx::result r;
    if (user_id && unread_only) {
      r = w.exec_params(
          "select id, user_id, type, title, message, read_at, related_job_id, related_task_id, related_scene_id, "
          "metadata, created_at from notifications where (user_id=$1 or user_id is null) and read_at is null "
          "order by created_at desc limit $2 offset $3",
          *user_id, effectiveLimit, effectiveOffset);
    } else if (user_id) {
      r = w.exec_params(
          "select id, user_id, type, title, message, read_at, related_job_id, related_task_id, related_scene_id, "
          "metadata, created_at from notifications where user_id=$1 or user_id is null "
          "order by created_at desc limit $2 offset $3",
          *user_id, effectiveLimit, effectiveOffset);
    } else if (unread_only) {
      r = w.exec_params(
          "select id, user_id, type, title, message, read_at, related_job_id, related_task_id, related_scene_id, "
          "metadata, created_at from notifications where read_at is null "
          "order by created_at desc limit $1 offset $2",
          effectiveLimit, effectiveOffset);
    } else {
      r = w.exec_params(
          "select id, user_id, type, title, message, read_at, related_job_id, related_task_id, related_scene_id, "
          "metadata, created_at from notifications order by created_at desc limit $1 offset $2",
          effectiveLimit, effectiveOffset);
    }

    std::vector<DbNotification> notifications;
    notifications.reserve(r.size());
    std::transform(r.begin(), r.end(), std::back_inserter(notifications),
                   [](const auto& row) { return row_to_notification(row); });
    w.commit();
    return notifications;
  }

  bool mark_notification_read(const std::string& notification_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("mark_notification_read id=" << notification_id);
    auto r = w.exec_params("update notifications set read_at=now() where id=$1 returning id", notification_id);
    w.commit();
    return !r.empty();
  }

  bool mark_all_notifications_read(const std::optional<std::string>& user_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("mark_all_notifications_read user_id=" << (user_id ? *user_id : "none"));
    if (user_id) {
      w.exec_params("update notifications set read_at=now() where (user_id=$1 or user_id is null) and read_at is null",
                    *user_id);
    } else {
      w.exec_params("update notifications set read_at=now() where read_at is null");
    }
    w.commit();
    return true;
  }

  uint32_t count_unread_notifications(const std::optional<std::string>& user_id)
  {
    pqxx::work w(conn());
    LOG_DEBUG("count_unread_notifications user_id=" << (user_id ? *user_id : "none"));
    int count = 0;
    if (user_id) {
      auto r = w.exec_params1(
          "select count(*) from notifications where (user_id=$1 or user_id is null) and read_at is null", *user_id);
      count = r[0].as<int>();
    } else {
      auto r = w.exec_params1("select count(*) from notifications where read_at is null");
      count = r[0].as<int>();
    }
    w.commit();
    return static_cast<uint32_t>(count);
  }

  DbNotification upsert_job_notification(const DbNotification& notification)
  {
    pqxx::work w(conn());
    LOG_DEBUG("upsert_job_notification job_id=" << notification.related_job_id << " type=" << notification.type);
    
    // For job_progress notifications, update existing one if it exists
    if (notification.type == "job_progress" && !notification.related_job_id.empty()) {
      auto existing = w.exec_params(
          "select id, user_id, type, title, message, read_at, related_job_id, related_task_id, related_scene_id, "
          "metadata, created_at from notifications where related_job_id=$1 and type='job_progress' and read_at is null "
          "order by created_at desc limit 1",
          notification.related_job_id);
      
      if (!existing.empty()) {
        // Update existing notification
        std::string notification_id = existing[0][0].as<std::string>();
        w.exec_params(
            "update notifications set title=$1, message=$2 where id=$3",
            notification.title, 
            notification.message.empty() ? std::nullopt : std::optional<std::string>(notification.message),
            notification_id);
        w.commit();
        // Return updated notification
        pqxx::work w2(conn());
        auto updated = w2.exec_params(
            "select id, user_id, type, title, message, read_at, related_job_id, related_task_id, related_scene_id, "
            "metadata, created_at from notifications where id=$1",
            notification_id);
        w2.commit();
        if (!updated.empty()) {
          return row_to_notification(updated[0]);
        }
      }
    }
    
    // No existing notification found, insert new one
    w.commit();
    return insert_notification(notification);
  }

  void delete_job_progress_notifications(const std::string& job_id)
  {
    if (job_id.empty()) return;
    pqxx::work w(conn());
    LOG_DEBUG("delete_job_progress_notifications job_id=" << job_id);
    w.exec_params("delete from notifications where related_job_id=$1 and type='job_progress'", job_id);
    w.commit();
  }
