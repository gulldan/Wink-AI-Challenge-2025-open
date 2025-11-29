#pragma once

#include "db/Types.h"

// Database operations namespace
// Types are defined in db/Types.h for better organization

namespace db {
void                  init();
void                  upsert_task(const DbTask& t);
std::optional<DbTask> get_task(const std::string& id);
std::optional<DbTask> find_task_by_hash(const std::string& file_hash);
std::vector<DbTask>   list_tasks(std::size_t limit, std::size_t offset, bool onlyParsed);
std::vector<DbTask>   list_deleted_tasks_with_storage();
void                  set_task_status(const std::string& id, int status);
void                  set_selected_scene(const std::string& task_id, const std::string& scene_id);
void                  mark_task_deleted(const std::string& task_id);
void                  clear_task_source(const std::string& task_id);
uint32_t              count_scenes(const std::string& task_id);
void                  set_parse_started_at(const std::string& task_id, long long started_at_ms);
void set_parse_stats(const std::string& task_id, long long finished_at_ms, int duration_ms, int page_count,
                     double pages_per_min, const std::string& encoding);
std::optional<DbScene>       update_scene_entities(const std::string&              scene_id,
                                                   const std::vector<std::string>& characters,
                                                   const std::vector<std::string>& locations,
                                                   const std::vector<std::string>& props, const std::string& tone,
                                                   const std::string& visual_style, const std::string& time_of_day,
                                                   const std::string& updated_by);
ShotUpdateResult             update_shot_entities(const std::vector<ShotEntitiesUpdate>& updates,
                                                  const std::string&                     default_updated_by);
std::vector<SceneAuditEvent> list_scene_audit(const std::string& scene_id, std::size_t limit,
                                              std::size_t offset);
std::vector<ShotAuditEvent>  list_shot_audit(const std::string& shot_id, std::size_t limit,
                                             std::size_t offset);
void                         insert_scenes(const std::vector<DbScene>& scenes);
std::vector<DbScene>         list_scenes(const std::string& task_id);
std::optional<DbScene>       get_scene(const std::string& scene_id);
void                         insert_shots(const std::vector<DbShot>& shots);
std::vector<DbShot>          list_shots(const std::string& scene_id);
std::optional<DbShot>        get_shot(const std::string& shot_id);
DbShot                 insert_custom_shot(const DbShot& shot, const std::optional<std::string>& afterShotId);
std::optional<DbShot>  update_shot_script(const DbShot& shot);
bool                   delete_shot(const std::string& shot_id);
void                   insert_shot_audit(const DbShot& shot, const std::string& updated_by);
std::optional<DbScene> set_scene_quality(const std::string& task_id, const std::string& scene_id,
                                         int quality);
DbGeneration           insert_generation(const DbGeneration& g);
std::vector<DbGeneration>   list_generations(const std::string& task_id);
std::optional<DbGeneration> get_generation(const std::string& generation_id);
void                        delete_task_content(const std::string& task_id);
std::vector<DbExportJob>    list_export_jobs_for_task(const std::string& task_id);
std::vector<DbFrameJob>     list_frame_jobs_for_task(const std::string& task_id);
DbFrame                     append_frame(const DbFrame& frame);
DbFrame                     insert_frame_after(const DbFrame& frame, const std::string& after_frame_id);
DbFrame                     prepend_frame(const DbFrame& frame);
DbFrame                     update_frame_meta(const std::string& frame_id, const DbFrame& frame);
std::vector<DbFrame>        list_frames(const std::string& scene_id);
std::vector<DbFrame>        list_frames_by_ids(const std::vector<std::string>& frame_ids);
std::optional<DbFrame>      get_frame(const std::string& frame_id);
bool           reorder_frames(const std::string& scene_id, const std::vector<std::string>& frame_ids);
DbFrameComment create_frame_comment(const DbFrameComment& comment);
std::vector<DbFrameComment> list_frame_comments(const std::string& frame_id);
bool                        delete_frame_comment(const std::string& comment_id);
DbFrameJob                  insert_frame_job(const DbFrameJob& job);
std::optional<DbFrameJob>   get_frame_job(const std::string& id);
std::vector<DbFrameJob>     list_frame_jobs(std::size_t limit, std::size_t offset,
                                            const std::optional<std::string>& task_id,
                                            const std::optional<std::string>& scene_id,
                                            const std::optional<std::string>& generation_id,
                                            const std::optional<int>& job_type, const std::optional<int>& status);
std::vector<DbFrameJob>     list_frame_jobs_by_status(const std::vector<int>& statuses, std::size_t limit);
void update_frame_job_status(const std::string& id, int status, int progress, const std::string& error,
                             const std::optional<std::string>& result_url);
DbFrameJobEvent              insert_frame_job_event(const DbFrameJobEvent& event);
std::vector<DbFrameJobEvent> list_frame_job_events(const std::string& job_id);
DbExportJob                  insert_export_job(const DbExportJob& job);
std::optional<DbExportJob>   get_export_job(const std::string& id);
std::vector<DbExportJob>     list_export_jobs(std::size_t limit, std::size_t offset,
                                              const std::optional<std::string>& task_id,
                                              const std::optional<std::string>& scene_id,
                                              const std::optional<int>& format, const std::optional<int>& scope,
                                              const std::optional<int>& status);
DbExportJob                  update_export_job_status(const std::string& id, int status, int progress,
                                                      const std::string& error);
DbExportJob                  update_export_job_artifact(const std::string& id, int status, int progress,
                                                        const std::string& artifact_url,
                                                        const std::string& artifact_storage_key, const std::string& error);
int                          count_active_export_jobs();
std::vector<DbExportJob>     list_expired_export_jobs(std::size_t limit);
DbExportJob                  mark_export_job_expired(const std::string& id);
void                         delete_export_job(const std::string& id);
DbJob                        insert_job(const DbJob& job);
std::optional<DbJob>         get_job(const std::string& id);
std::vector<DbJob> list_jobs(std::size_t limit, std::size_t offset, const std::optional<std::string>& task_id,
                             const std::optional<int>& job_type);
void update_job_status(const std::string& id, int status, int progress, const std::string& error,
                       const std::string& result_url);
// Check if there are active jobs (pending or running) for a scene
// scene_id is extracted from job metadata JSON
bool has_active_job_for_scene(const std::string& scene_id, int job_type);
// Notifications
DbNotification              insert_notification(const DbNotification& notification);
std::vector<DbNotification> list_notifications(std::size_t limit, std::size_t offset,
                                               const std::optional<std::string>& user_id, bool unread_only);
bool                        mark_notification_read(const std::string& notification_id);
bool                        mark_all_notifications_read(const std::optional<std::string>& user_id);
uint32_t                    count_unread_notifications(const std::optional<std::string>& user_id);
// Update or insert notification for a job (updates existing job_progress notifications)
DbNotification upsert_job_notification(const DbNotification& notification);
// Delete job_progress notifications for a job (when job completes)
void delete_job_progress_notifications(const std::string& job_id);
}  // namespace db
