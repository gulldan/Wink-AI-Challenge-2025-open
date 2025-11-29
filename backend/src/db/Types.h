#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Database entity types - separated from Db.h for better organization

struct DbTask {
  std::string id, filename, content_type, source_url, selected_scene_id;
  int         status              = 0;
  long long   parse_started_at    = 0;
  long long   parse_finished_at   = 0;
  int         parse_duration_ms   = 0;
  int         parse_page_count    = 0;
  double      parse_pages_per_min = 0.0;
  std::string parse_encoding;
  std::string file_hash;
  uint64_t    file_size = 0;
  std::string deleted_at;
  uint32_t    scene_count  = 0;
  bool        is_duplicate = false;
  std::string duplicate_task_id;
};

struct DbScene {
  std::string              id, task_id, title, text;
  uint32_t                 index   = 0;
  int                      quality = 0;
  std::vector<std::string> characters;
  std::vector<std::string> locations;
  std::vector<std::string> props;
  std::string              tone;
  std::string              visual_style;
  std::string              time_of_day;
  int                      entities_version = 1;
};

struct DbShot {
  std::string              id, scene_id, description, camera, action, notes;
  uint32_t                 index = 0;
  std::vector<std::string> characters;
  std::vector<std::string> locations;
  std::vector<std::string> props;
  std::string              tone;
  std::string              visual_style;
  std::string              time_of_day;
  int                      shot_duration    = 0;
  int                      entities_version = 1;
};

struct DbGeneration {
  std::string id, task_id, scene_id, image_url, storage_key;
  int         quality = 0;
};

struct DbFrame {
  std::string id;
  std::string scene_id;
  std::string generation_id;
  uint32_t    index = 0;
  std::string title;
  std::string description;
  std::string notes;
  std::string image_url;
  std::string previous_image_url;
  std::string author;
  std::string metadata;
  std::string created_at;
  std::string updated_at;
};

struct DbFrameComment {
  std::string id;
  std::string frame_id;
  std::string author;
  std::string message;
  std::string created_at;
  std::string updated_at;
};

struct DbFrameJob {
  std::string id;
  int         job_type = 0;
  int         status   = 0;
  int         progress = 0;
  std::string task_id;
  std::string scene_id;
  std::string generation_id;
  std::string frame_id;
  std::string author;
  std::string request_payload;
  std::string result_url;
  std::string artifact_storage_key;
  std::string error;
  std::string created_at;
  std::string updated_at;
};

struct DbFrameJobEvent {
  std::string id;
  std::string job_id;
  int         status   = 0;
  int         progress = 0;
  std::string message;
  std::string created_at;
};

struct DbExportJob {
  std::string              id;
  std::string              task_id;
  std::string              scene_id;
  std::vector<std::string> frame_ids;
  int                      format   = 0;
  int                      scope    = 0;
  int                      quality  = 0;
  int                      status   = 0;
  int                      progress = 0;
  std::string              artifact_url;
  std::string              artifact_storage_key;
  std::string              error;
  int                      ttl_seconds = 0;
  std::string              created_at;
  std::string              updated_at;
  std::string              expires_at;
  long long                expires_at_epoch = 0;
};

struct DbJob {
  std::string id;
  std::string task_id;
  int         job_type = 0;
  int         status   = 0;
  int         progress = 0;
  std::string error;
  std::string result_url;
  std::string metadata;
  std::string created_at;
  std::string updated_at;
};

struct ShotEntitiesUpdate {
  std::string              shot_id;
  std::vector<std::string> characters;
  std::vector<std::string> locations;
  std::vector<std::string> props;
  std::string              tone;
  std::string              visual_style;
  std::string              time_of_day;
  int                      shot_duration = 0;
  std::string              updated_by;
};

struct ShotUpdateResult {
  std::vector<DbShot>      updated;
  std::vector<std::string> missing;
};

struct SceneAuditEvent {
  std::string              id;
  std::string              scene_id;
  std::string              updated_by;
  std::string              updated_at;
  std::vector<std::string> characters;
  std::vector<std::string> locations;
  std::vector<std::string> props;
  std::string              tone;
  std::string              visual_style;
  std::string              time_of_day;
  int                      entities_version = 1;
};

struct ShotAuditEvent {
  std::string              id;
  std::string              shot_id;
  std::string              scene_id;
  std::string              updated_by;
  std::string              updated_at;
  std::vector<std::string> characters;
  std::vector<std::string> locations;
  std::vector<std::string> props;
  std::string              tone;
  std::string              visual_style;
  std::string              time_of_day;
  int                      shot_duration    = 0;
  int                      entities_version = 1;
};

struct DbNotification {
  std::string id;
  std::string user_id;  // For future authentication, currently empty
  std::string type;     // 'job_completed', 'job_failed', 'job_progress', 'system'
  std::string title;
  std::string message;
  std::string read_at;
  std::string related_job_id;
  std::string related_task_id;
  std::string related_scene_id;
  std::string metadata;  // JSON string
  std::string created_at;
};
