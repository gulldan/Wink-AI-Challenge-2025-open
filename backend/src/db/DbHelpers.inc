namespace
{
  std::once_flag g_schema_once;
  std::string g_conninfo;
  thread_local std::unique_ptr<pqxx::connection> t_conn;

  std::string build_conninfo(const config::Database& c)
  {
    return "host=" + c.host + " port=" + std::to_string(c.port) + " dbname=" + c.name + " user=" + c.user +
           " password=" + c.password + " application_name=" + c.applicationName;
  }

  pqxx::connection& conn()
  {
    if (g_conninfo.empty()) {
      const auto& cfg = config::get().database;
      g_conninfo = build_conninfo(cfg);
    }
    if (!t_conn || !t_conn->is_open()) {
      t_conn = std::make_unique<pqxx::connection>(g_conninfo);
      LOG_INFO("Opening Postgres connection for thread " << std::this_thread::get_id());
    }
    return *t_conn;
  }

  std::string field_or_empty(const pqxx::row& row, pqxx::row::size_type idx)
  {
    return row[idx].is_null() ? std::string{} : row[idx].as<std::string>();
  }

  void seed_demo_data();

  std::vector<std::string> deserialize_list(const std::string& raw);
  std::string serialize_list(const std::vector<std::string>& items);

long long field_or_zero_ll(const pqxx::row& row, pqxx::row::size_type idx)
  {
    return row[idx].is_null() ? 0 : row[idx].as<long long>();
  }

  int field_or_zero_int(const pqxx::row& row, pqxx::row::size_type idx)
  {
    return row[idx].is_null() ? 0 : row[idx].as<int>();
  }

double field_or_zero_double(const pqxx::row& row, pqxx::row::size_type idx)
{
  return row[idx].is_null() ? 0.0 : row[idx].as<double>();
}

DbJob row_to_job(const pqxx::row& row)
{
  DbJob job;
  job.id = row[0].as<std::string>();
  job.task_id = field_or_empty(row, 1);
  job.job_type = row[2].as<int>();
  job.status = row[3].as<int>();
  job.progress = row[4].as<int>();
  job.error = field_or_empty(row, 5);
  job.result_url = field_or_empty(row, 6);
  job.metadata = field_or_empty(row, 7);
  job.created_at = field_or_empty(row, 8);
  job.updated_at = field_or_empty(row, 9);
  return job;
}

DbShot row_to_shot(const pqxx::row& row)
{
  DbShot shot;
  shot.id = row[0].c_str();
  shot.scene_id = row[1].c_str();
  shot.index = static_cast<uint32_t>(row[2].as<int>());
  shot.description = row[3].c_str();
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
  return shot;
}

DbNotification row_to_notification(const pqxx::row& row)
{
  DbNotification notification;
  notification.id = row[0].as<std::string>();
  notification.user_id = field_or_empty(row, 1);
  notification.type = field_or_empty(row, 2);
  notification.title = field_or_empty(row, 3);
  notification.message = field_or_empty(row, 4);
  notification.read_at = field_or_empty(row, 5);
  notification.related_job_id = field_or_empty(row, 6);
  notification.related_task_id = field_or_empty(row, 7);
  notification.related_scene_id = field_or_empty(row, 8);
  notification.metadata = field_or_empty(row, 9);
  notification.created_at = field_or_empty(row, 10);
  return notification;
}

DbFrame row_to_frame(const pqxx::row& row)
{
  DbFrame frame;
  frame.id = row[0].as<std::string>();
  frame.scene_id = row[1].as<std::string>();
  frame.index = static_cast<uint32_t>(row[2].as<int>());
  frame.generation_id = field_or_empty(row, 3);
  frame.title = field_or_empty(row, 4);
  frame.description = field_or_empty(row, 5);
  frame.notes = field_or_empty(row, 6);
  frame.image_url = field_or_empty(row, 7);
  frame.previous_image_url = field_or_empty(row, 8);
  frame.author = field_or_empty(row, 9);
  frame.metadata = field_or_empty(row, 10);
  frame.created_at = field_or_empty(row, 11);
  frame.updated_at = field_or_empty(row, 12);
  return frame;
}

DbFrameComment row_to_frame_comment(const pqxx::row& row)
{
  DbFrameComment comment;
  comment.id = row[0].as<std::string>();
  comment.frame_id = row[1].as<std::string>();
  comment.author = field_or_empty(row, 2);
  comment.message = field_or_empty(row, 3);
  comment.created_at = field_or_empty(row, 4);
  comment.updated_at = field_or_empty(row, 5);
  return comment;
}

DbTask row_to_task(const pqxx::row& row)
{
  DbTask t;
  t.id = row[0].as<std::string>();
  t.filename = row[1].as<std::string>();
  t.content_type = field_or_empty(row, 2);
  t.source_url = field_or_empty(row, 3);
  t.status = row[4].as<int>();
  t.selected_scene_id = field_or_empty(row, 5);
  t.parse_started_at = field_or_zero_ll(row, 6);
  t.parse_finished_at = field_or_zero_ll(row, 7);
  t.parse_duration_ms = field_or_zero_int(row, 8);
  t.parse_page_count = field_or_zero_int(row, 9);
  t.parse_pages_per_min = field_or_zero_double(row, 10);
  t.parse_encoding = field_or_empty(row, 11);
  if (row.size() > 12)
    t.file_hash = field_or_empty(row, 12);
  if (row.size() > 13)
    t.file_size = row[13].is_null() ? 0 : static_cast<uint64_t>(row[13].as<long long>());
  if (row.size() > 14)
    t.deleted_at = field_or_empty(row, 14);
  if (row.size() > 15)
    t.scene_count = row[15].is_null() ? 0 : row[15].as<int>();
  if (row.size() > 16)
    t.is_duplicate = !row[16].is_null() && row[16].as<int>() > 1;
  return t;
}

DbFrameJob row_to_frame_job(const pqxx::row& row)
{
  DbFrameJob job;
  job.id = row[0].as<std::string>();
  job.job_type = row[1].as<int>();
  job.status = row[2].as<int>();
  job.progress = row[3].as<int>();
  job.task_id = field_or_empty(row, 4);
  job.scene_id = field_or_empty(row, 5);
  job.generation_id = field_or_empty(row, 6);
  job.frame_id = field_or_empty(row, 7);
  job.author = field_or_empty(row, 8);
  job.request_payload = field_or_empty(row, 9);
  job.result_url = field_or_empty(row, 10);
  job.artifact_storage_key = field_or_empty(row, 11);
  job.error = field_or_empty(row, 12);
  job.created_at = field_or_empty(row, 13);
  job.updated_at = field_or_empty(row, 14);
  return job;
}

DbFrameJobEvent row_to_frame_job_event(const pqxx::row& row)
{
  DbFrameJobEvent event;
  event.id = row[0].as<std::string>();
  event.job_id = row[1].as<std::string>();
  event.status = row[2].as<int>();
  event.progress = row[3].as<int>();
  event.message = field_or_empty(row, 4);
  event.created_at = field_or_empty(row, 5);
  return event;
}

int clamp_limit(std::size_t value, std::size_t fallback = 50)
{
  const std::size_t minValue = 1;
  const std::size_t maxValue = 500;
  std::size_t effective = value == 0 ? fallback : value;
  effective = std::clamp(effective, minValue, maxValue);
  return static_cast<int>(effective);
}

int clamp_offset(std::size_t value)
{
  const std::size_t maxValue = 10'000;
  std::size_t effective = std::min(value, maxValue);
  return static_cast<int>(effective);
}

std::string serialize_list(const std::vector<std::string>& values)
{
  if (values.empty())
    return {};
    std::ostringstream oss;
    for (std::size_t i = 0; i < values.size(); ++i) {
      if (i)
        oss << '\n';
      oss << values[i];
    }
    return oss.str();
  }

  std::vector<std::string> deserialize_list(const std::string& raw)
  {
    std::vector<std::string> out;
    if (raw.empty())
      return out;
    std::istringstream ss(raw);
    std::string line;
    while (std::getline(ss, line)) {
      out.emplace_back(line);
    }
    return out;
  }

  DbScene row_to_scene(const pqxx::row& row)
  {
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
    scene.entities_version = field_or_zero_int(row, 12);
    return scene;
  }

  DbGeneration row_to_generation(const pqxx::row& row)
  {
    DbGeneration g;
    g.id = row[0].as<std::string>();
    g.task_id = row[1].as<std::string>();
    g.scene_id = row[2].as<std::string>();
    g.quality = row[3].as<int>();
    g.image_url = field_or_empty(row, 4);
    g.storage_key = field_or_empty(row, 5);
    return g;
  }

  DbExportJob row_to_export_job(const pqxx::row& row)
  {
    DbExportJob job;
    job.id = row[0].as<std::string>();
    job.task_id = row[1].as<std::string>();
    job.scene_id = field_or_empty(row, 2);
    job.frame_ids = deserialize_list(field_or_empty(row, 3));
    job.format = field_or_zero_int(row, 4);
    job.scope = field_or_zero_int(row, 5);
    job.quality = field_or_zero_int(row, 6);
    job.status = field_or_zero_int(row, 7);
    job.progress = field_or_zero_int(row, 8);
    job.artifact_url = field_or_empty(row, 9);
    job.artifact_storage_key = field_or_empty(row, 10);
    job.error = field_or_empty(row, 11);
    job.ttl_seconds = field_or_zero_int(row, 12);
    job.created_at = field_or_empty(row, 13);
    job.updated_at = field_or_empty(row, 14);
    job.expires_at = field_or_empty(row, 15);
    if (row.size() > 16)
      job.expires_at_epoch = field_or_zero_ll(row, 16);
    return job;
  }
} // namespace

namespace
{
  void seed_demo_data()
  {
    pqxx::work w(conn());
    auto count = w.exec1("select count(*) from tasks")[0].as<long long>();
    w.commit();
    if (count > 0) {
      LOG_INFO("Skipping demo seed because database already has " << count << " task(s)");
      return;
    }

    LOG_INFO("Seeding demo storyboard data");

    const auto make_task = [](const std::string& id, const std::string& filename, int status,
                              const std::string& selected_scene_id) {
      return DbTask{
          id,    filename, "application/pdf", "https://mock.storage/" + id + "/source.pdf", selected_scene_id,
          status};
    };

    DbTask task1 = make_task("task-1", "Сценарий ночного города.pdf", 3, "task-1-scene-2");
    DbTask task2 = make_task("task-2", "История экспедиции.pdf", 2, "");

    db::upsert_task(task1);
    db::upsert_task(task2);

    const auto make_scene = [](const std::string& task_id, uint32_t index, const std::string& title,
                               const std::string& text, int quality) {
      DbScene scene;
      scene.id = task_id + "-scene-" + std::to_string(index + 1);
      scene.task_id = task_id;
      scene.index = index;
      scene.title = title;
      scene.text = text;
      scene.quality = quality;
      scene.time_of_day = (index % 2 == 0) ? "day" : "night";
      scene.characters = {"Hero", "Partner"};
      scene.locations = {"City"};
      scene.props = {"Phone"};
      scene.tone = "dramatic";
      scene.visual_style = "neo-noir";
      return scene;
    };

    std::vector<DbScene> scenes = {
        make_scene(task1.id, 0, "В переулке", "Герой спешит по мокрой мостовой", 2),
        make_scene(task1.id, 1, "Скрытый наблюдатель", "Подозрительная фигура наблюдает из тени", 3),
        make_scene(task2.id, 0, "Прибытие", "Команда высаживается на незнакомую планету", 1),
        make_scene(task2.id, 1, "Буря", "Неожиданная песчаная буря накрывает лагерь", 2)};

    db::insert_scenes(scenes);

    auto build_shots = [](const DbScene& scene, const std::string& filename) {
      const std::string base_notes = "Авто: " + filename;
      std::vector<DbShot> result;
      result.resize(3);
      for (int j = 0; j < 3; ++j) {
        DbShot shot;
        shot.id = scene.id + "-shot-" + std::to_string(j + 1);
        shot.scene_id = scene.id;
        shot.index = static_cast<uint32_t>(j);
        if (j == 0) {
          shot.description = "Открываем сцену «" + scene.title + "» широким планом";
          shot.camera = "Wide establishing";
          shot.action = "Персонажи занимают пространство";
        } else if (j == 1) {
          shot.description = "Переходим на средний план для развития действия";
          shot.camera = "Medium follow";
          shot.action = "Напряжение возрастает";
        } else {
          shot.description = "Закрепляем эмоцию крупным планом";
          shot.camera = "Close reaction";
          shot.action = "Эмоциональный акцент";
        }
        shot.notes = base_notes;
        shot.characters = scene.characters;
        shot.locations = scene.locations;
        shot.props = scene.props;
        shot.tone = scene.tone;
        shot.visual_style = scene.visual_style;
        shot.time_of_day = scene.time_of_day;
        shot.shot_duration = 5 + j * 3;
        result[j] = std::move(shot);
      }
      return result;
    };

    std::vector<DbShot> shots;
    shots.reserve(scenes.size() * 3);
    for (const auto& scene : scenes) {
      const std::string filename = scene.task_id == task1.id ? task1.filename : task2.filename;
      auto per_scene = build_shots(scene, filename);
      shots.insert(shots.end(), per_scene.begin(), per_scene.end());
    }
    db::insert_shots(shots);

    std::vector<DbGeneration> gens = {
        DbGeneration{"gen-1", task1.id, "task-1-scene-2", "https://images.mock/gen-1.png",
                     "task-1/task-1-scene-2/gen-1.png", 3},
        DbGeneration{"gen-2", task1.id, "task-1-scene-2", "https://images.mock/gen-2.png",
                     "task-1/task-1-scene-2/gen-2.png", 2}};

    for (auto& g : gens)
      db::insert_generation(g);

    LOG_INFO("Demo storyboard data inserted");
  }
} // namespace
