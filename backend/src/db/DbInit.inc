  void init()
  {
    std::call_once(g_schema_once, [] {
      const auto& cfg = config::get().database;
      g_conninfo = build_conninfo(cfg);
      LOG_INFO("Ensuring schema on host=" << cfg.host << " db=" << cfg.name);
      pqxx::work w(conn());
      w.exec0(R"SQL(
        create table if not exists tasks(
          id text primary key,
          filename text not null,
          content_type text,
          source_url text,
          status int not null default 1,
          selected_scene_id text,
          parse_started_at bigint,
          parse_finished_at bigint,
          parse_duration_ms int,
          parse_page_count int,
          parse_pages_per_min double precision,
          parse_encoding text,
          file_hash text,
          file_size bigint,
          deleted_at timestamptz
        );
        create table if not exists scenes(
          id text primary key,
          task_id text not null references tasks(id) on delete cascade,
          idx int not null,
          title text not null,
          txt text not null,
          quality int not null default 0,
          characters text,
          locations text,
          props text,
          tone text,
          visual_style text,
          time_of_day text,
          entities_version int not null default 1
        );
        create index if not exists scenes_task_idx on scenes(task_id, idx);
        create table if not exists generations(
          id text primary key,
          task_id text not null references tasks(id) on delete cascade,
          scene_id text not null references scenes(id) on delete cascade,
          quality int not null,
          image_url text not null,
          storage_key text not null
        );
        create index if not exists generations_task_idx on generations(task_id);
        create table if not exists shots(
          id text primary key,
          scene_id text not null references scenes(id) on delete cascade,
          idx int not null,
          description text not null,
          camera text,
          action text,
          notes text,
          characters text,
          locations text,
          props text,
          tone text,
          visual_style text,
          time_of_day text,
          shot_duration int,
          entities_version int not null default 1
        );
        create index if not exists shots_scene_idx on shots(scene_id, idx);
        create table if not exists frames(
          id text primary key,
          scene_id text not null references scenes(id) on delete cascade,
          idx int not null,
          generation_id text,
          title text,
          description text,
          notes text,
          image_url text,
          previous_image_url text,
          author text,
          metadata text,
          created_at timestamptz not null default now(),
          updated_at timestamptz not null default now()
        );
        create index if not exists frames_scene_idx on frames(scene_id, idx);
        create table if not exists frame_comments(
          id text primary key,
          frame_id text not null references frames(id) on delete cascade,
          author text,
          message text not null,
          created_at timestamptz not null default now(),
          updated_at timestamptz not null default now()
        );
        create index if not exists frame_comments_frame_idx on frame_comments(frame_id, created_at asc);
        create table if not exists frame_jobs(
          id text primary key,
          job_type int not null,
          status int not null,
          progress int not null default 0,
          task_id text,
          scene_id text,
          generation_id text,
          frame_id text,
          author text,
          request_payload text,
          result_url text,
          artifact_storage_key text,
          error text,
          created_at timestamptz not null default now(),
          updated_at timestamptz not null default now()
        );
        create index if not exists frame_jobs_task_idx on frame_jobs(task_id, scene_id, generation_id);
        create index if not exists frame_jobs_status_idx on frame_jobs(status, job_type);
        create table if not exists frame_job_events(
          id text primary key,
          job_id text not null references frame_jobs(id) on delete cascade,
          status int not null,
          progress int not null,
          message text,
          created_at timestamptz not null default now()
        );
        create index if not exists frame_job_events_job_idx on frame_job_events(job_id, created_at asc);
        create table if not exists export_jobs(
          id text primary key,
          task_id text not null references tasks(id) on delete cascade,
          scene_id text references scenes(id) on delete set null,
          frame_ids text,
          format int not null,
          scope int not null,
          quality int not null,
          status int not null,
          progress int not null default 0,
          artifact_url text,
          artifact_storage_key text,
          error text,
          ttl_seconds int not null,
          expires_at timestamptz not null,
          created_at timestamptz not null default now(),
          updated_at timestamptz not null default now()
        );
        create index if not exists export_jobs_task_idx on export_jobs(task_id, created_at desc);
        create index if not exists export_jobs_status_idx on export_jobs(status, expires_at);
        create table if not exists scene_entity_audit(
          id bigserial primary key,
          scene_id text not null references scenes(id) on delete cascade,
          updated_by text,
          updated_at timestamptz not null default now(),
          characters text,
          locations text,
          props text,
          tone text,
          visual_style text,
          time_of_day text,
          entities_version int not null
        );
        create index if not exists scene_entity_audit_scene_id_idx on scene_entity_audit(scene_id, updated_at desc);
        create table if not exists shot_entity_audit(
          id bigserial primary key,
          shot_id text not null references shots(id) on delete cascade,
          scene_id text not null,
          updated_by text,
          updated_at timestamptz not null default now(),
          characters text,
          locations text,
          props text,
          tone text,
          visual_style text,
          time_of_day text,
          shot_duration int,
          entities_version int not null
        );
        create index if not exists shot_entity_audit_shot_id_idx on shot_entity_audit(shot_id, updated_at desc);
        create table if not exists jobs(
          id text primary key,
          task_id text references tasks(id) on delete cascade,
          job_type int not null,
          status int not null,
          progress int not null default 0,
          error text,
          result_url text,
          metadata text,
          created_at timestamptz not null default now(),
          updated_at timestamptz not null default now()
        );
        create index if not exists jobs_task_id_idx on jobs(task_id);
        create index if not exists jobs_type_idx on jobs(job_type);
        create table if not exists notifications(
          id text primary key,
          user_id text,
          type text not null,
          title text not null,
          message text,
          read_at timestamptz,
          related_job_id text references jobs(id) on delete set null,
          related_task_id text references tasks(id) on delete cascade,
          related_scene_id text references scenes(id) on delete set null,
          metadata jsonb,
          created_at timestamptz not null default now()
        );
        create index if not exists notifications_user_unread_idx on notifications(user_id, read_at) where read_at is null;
        create index if not exists notifications_created_idx on notifications(created_at desc);
        create index if not exists notifications_job_idx on notifications(related_job_id) where related_job_id is not null;
        create index if not exists notifications_task_idx on notifications(related_task_id) where related_task_id is not null;
        create index if not exists notifications_scene_idx on notifications(related_scene_id) where related_scene_id is not null;
      )SQL");
      w.exec0("alter table tasks add column if not exists parse_started_at bigint;");
      w.exec0("alter table tasks add column if not exists parse_finished_at bigint;");
      w.exec0("alter table tasks add column if not exists parse_duration_ms int;");
      w.exec0("alter table tasks add column if not exists parse_page_count int;");
      w.exec0("alter table tasks add column if not exists parse_pages_per_min double precision;");
      w.exec0("alter table tasks add column if not exists parse_encoding text;");
      w.exec0("alter table tasks add column if not exists file_hash text;");
      w.exec0("alter table tasks add column if not exists file_size bigint;");
      w.exec0("alter table tasks add column if not exists deleted_at timestamptz;");
      w.exec0("create unique index if not exists tasks_file_hash_active_idx on tasks(file_hash) "
              "where deleted_at is null and file_hash is not null;");
      w.exec0("create index if not exists tasks_deleted_at_idx on tasks(deleted_at);");
      w.exec0("alter table scenes add column if not exists characters text;");
      w.exec0("alter table scenes add column if not exists locations text;");
      w.exec0("alter table scenes add column if not exists props text;");
      w.exec0("alter table scenes add column if not exists tone text;");
      w.exec0("alter table scenes add column if not exists visual_style text;");
      w.exec0("alter table scenes add column if not exists time_of_day text;");
      w.exec0("alter table scenes add column if not exists entities_version int default 1;");
      w.exec0("alter table shots add column if not exists characters text;");
      w.exec0("alter table shots add column if not exists locations text;");
      w.exec0("alter table shots add column if not exists props text;");
      w.exec0("alter table shots add column if not exists tone text;");
      w.exec0("alter table shots add column if not exists visual_style text;");
      w.exec0("alter table shots add column if not exists time_of_day text;");
      w.exec0("alter table shots add column if not exists shot_duration int;");
      w.exec0("alter table shots add column if not exists entities_version int default 1;");
      w.commit();
      LOG_INFO("Database schema ensured");
      seed_demo_data();
    });
  }
