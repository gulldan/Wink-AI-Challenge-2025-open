#include "ProtoUtils.h"

#include <algorithm>
#include <sstream>

#include "../../Logger.h"
#include "../../TaskStorageUtils.h"
#include "../../utils/JsonUtils.h"

namespace task_service {

// Use common json_escape from utils
std::string json_escape(const std::string& s) {
  return utils::json_escape(s);
}

wink::v1::Task toProto(const DbTask& t) {
  wink::v1::Task out;
  out.set_id(t.id);
  out.set_filename(t.filename);
  out.set_content_type(t.content_type);
  out.set_source_url(t.source_url);
  out.set_status(static_cast<wink::v1::Status>(t.status));
  out.set_selected_scene_id(t.selected_scene_id);
  out.set_file_size(t.file_size);
  out.set_file_hash(t.file_hash);
  out.set_deleted_at(t.deleted_at);
  out.set_scene_count(t.scene_count);
  out.set_is_duplicate(t.is_duplicate);
  out.set_duplicate_task_id(t.duplicate_task_id);
  return out;
}

wink::v1::Shot toProto(const DbShot& s) {
  wink::v1::Shot out;
  out.set_id(s.id);
  out.set_scene_id(s.scene_id);
  out.set_index(s.index);
  out.set_description(s.description);
  out.set_camera(s.camera);
  out.set_action(s.action);
  out.set_notes(s.notes);
  for (const auto& value : s.characters) out.add_characters(value);
  for (const auto& value : s.locations) out.add_locations(value);
  for (const auto& value : s.props) out.add_props(value);
  out.set_tone(s.tone);
  out.set_visual_style(s.visual_style);
  out.set_time_of_day(s.time_of_day);
  out.set_entities_version(static_cast<uint32_t>(std::max(0, s.entities_version)));
  out.set_shot_duration(s.shot_duration);
  LOG_INFO("toProto: converting shot id="
           << s.id << " idx=" << s.index << " characters=" << s.characters.size()
           << " locations=" << s.locations.size() << " props=" << s.props.size() << " tone=" << s.tone
           << " visual_style=" << s.visual_style << " time_of_day=" << s.time_of_day
           << " shot_duration=" << s.shot_duration);
  return out;
}

wink::v1::Scene toProto(const DbScene& s) {
  wink::v1::Scene out;
  out.set_id(s.id);
  out.set_task_id(s.task_id);
  out.set_index(s.index);
  out.set_title(s.title);
  out.set_text(s.text);
  out.set_quality(static_cast<wink::v1::QualityLevel>(s.quality));
  for (const auto& value : s.characters) out.add_characters(value);
  for (const auto& value : s.locations) out.add_locations(value);
  for (const auto& value : s.props) out.add_props(value);
  if (!s.tone.empty())
    out.set_tone(s.tone);
  if (!s.visual_style.empty())
    out.set_visual_style(s.visual_style);
  if (!s.time_of_day.empty())
    out.set_time_of_day(s.time_of_day);
  out.set_entities_version(static_cast<uint32_t>(std::max(0, s.entities_version)));
  auto shots = db::list_shots(s.id);
  for (auto& shot : shots) *out.add_shots() = toProto(shot);
  return out;
}

wink::v1::SceneAuditEvent toProto(const SceneAuditEvent& e) {
  wink::v1::SceneAuditEvent out;
  out.set_id(e.id);
  out.set_scene_id(e.scene_id);
  out.set_updated_by(e.updated_by);
  out.set_updated_at(e.updated_at);
  for (const auto& value : e.characters) out.add_characters(value);
  for (const auto& value : e.locations) out.add_locations(value);
  for (const auto& value : e.props) out.add_props(value);
  if (!e.tone.empty())
    out.set_tone(e.tone);
  if (!e.visual_style.empty())
    out.set_visual_style(e.visual_style);
  if (!e.time_of_day.empty())
    out.set_time_of_day(e.time_of_day);
  out.set_entities_version(static_cast<uint32_t>(std::max(0, e.entities_version)));
  return out;
}

wink::v1::ShotAuditEvent toProto(const ShotAuditEvent& e) {
  wink::v1::ShotAuditEvent out;
  out.set_id(e.id);
  out.set_shot_id(e.shot_id);
  out.set_scene_id(e.scene_id);
  out.set_updated_by(e.updated_by);
  out.set_updated_at(e.updated_at);
  for (const auto& value : e.characters) out.add_characters(value);
  for (const auto& value : e.locations) out.add_locations(value);
  for (const auto& value : e.props) out.add_props(value);
  if (!e.tone.empty())
    out.set_tone(e.tone);
  if (!e.visual_style.empty())
    out.set_visual_style(e.visual_style);
  if (!e.time_of_day.empty())
    out.set_time_of_day(e.time_of_day);
  out.set_shot_duration(e.shot_duration);
  out.set_entities_version(static_cast<uint32_t>(std::max(0, e.entities_version)));
  return out;
}

wink::v1::Generation toProto(const DbGeneration& g) {
  wink::v1::Generation out;
  out.set_id(g.id);
  out.set_task_id(g.task_id);
  out.set_scene_id(g.scene_id);
  out.set_quality(static_cast<wink::v1::QualityLevel>(g.quality));
  out.set_image_url(g.image_url);
  out.set_storage_key(g.storage_key);
  return out;
}

wink::v1::Frame toProto(const DbFrame& f) {
  wink::v1::Frame out;
  out.set_id(f.id);
  out.set_scene_id(f.scene_id);
  out.set_generation_id(f.generation_id);
  out.set_index(f.index);
  out.set_title(f.title);
  out.set_description(f.description);
  out.set_notes(f.notes);
  out.set_image_url(f.image_url);
  out.set_previous_image_url(f.previous_image_url);
  out.set_author(f.author);
  out.set_metadata(f.metadata);
  out.set_created_at(f.created_at);
  out.set_updated_at(f.updated_at);
  return out;
}

wink::v1::FrameComment toProto(const DbFrameComment& c) {
  wink::v1::FrameComment out;
  out.set_id(c.id);
  out.set_frame_id(c.frame_id);
  out.set_author(c.author);
  out.set_message(c.message);
  out.set_created_at(c.created_at);
  out.set_updated_at(c.updated_at);
  return out;
}

wink::v1::ExportJob toProto(const DbExportJob& job) {
  wink::v1::ExportJob out;
  out.set_id(job.id);
  if (!job.task_id.empty())
    out.set_task_id(job.task_id);
  out.set_scene_id(job.scene_id);
  for (const auto& id : job.frame_ids) out.add_frame_ids(id);
  out.set_format(static_cast<wink::v1::ExportFormat>(job.format));
  out.set_scope(static_cast<wink::v1::ExportScope>(job.scope));
  out.set_quality(static_cast<wink::v1::QualityLevel>(job.quality));
  out.set_status(static_cast<wink::v1::ExportJobStatus>(job.status));
  out.set_progress(static_cast<uint32_t>(std::clamp(job.progress, 0, 100)));
  out.set_artifact_url(job.artifact_url);
  out.set_artifact_storage_key(job.artifact_storage_key);
  out.set_error(job.error);
  out.set_created_at(job.created_at);
  out.set_updated_at(job.updated_at);
  out.set_ttl_seconds(static_cast<uint32_t>(std::max(0, job.ttl_seconds)));
  return out;
}

wink::v1::FrameJob toProto(const DbFrameJob& job) {
  wink::v1::FrameJob out;
  out.set_id(job.id);
  out.set_job_type(static_cast<wink::v1::FrameJobType>(job.job_type));
  out.set_status(static_cast<wink::v1::FrameJobStatus>(job.status));
  out.set_progress(static_cast<uint32_t>(std::clamp(job.progress, 0, 100)));
  if (!job.task_id.empty())
    out.set_task_id(job.task_id);
  if (!job.scene_id.empty())
    out.set_scene_id(job.scene_id);
  if (!job.generation_id.empty())
    out.set_generation_id(job.generation_id);
  if (!job.frame_id.empty())
    out.set_frame_id(job.frame_id);
  out.set_author(job.author);
  out.set_request_payload(job.request_payload);
  out.set_result_url(job.result_url);
  out.set_artifact_storage_key(job.artifact_storage_key);
  out.set_error(job.error);
  out.set_created_at(job.created_at);
  out.set_updated_at(job.updated_at);
  return out;
}

wink::v1::FrameJobEvent toProto(const DbFrameJobEvent& event) {
  wink::v1::FrameJobEvent out;
  out.set_id(event.id);
  out.set_job_id(event.job_id);
  out.set_status(static_cast<wink::v1::FrameJobStatus>(event.status));
  out.set_progress(static_cast<uint32_t>(std::clamp(event.progress, 0, 100)));
  if (!event.message.empty())
    out.set_message(event.message);
  if (!event.created_at.empty())
    out.set_created_at(event.created_at);
  return out;
}

wink::v1::Job toProto(const DbJob& job) {
  wink::v1::Job out;
  out.set_id(job.id);
  if (!job.task_id.empty())
    out.set_task_id(job.task_id);
  out.set_job_type(static_cast<wink::v1::JobType>(job.job_type));
  out.set_status(static_cast<wink::v1::JobStatus>(job.status));
  out.set_progress(static_cast<uint32_t>(std::clamp(job.progress, 0, 100)));
  if (!job.error.empty())
    out.set_error(job.error);
  if (!job.result_url.empty())
    out.set_result_url(job.result_url);
  if (!job.metadata.empty())
    out.set_metadata(job.metadata);
  if (!job.created_at.empty())
    out.set_created_at(job.created_at);
  if (!job.updated_at.empty())
    out.set_updated_at(job.updated_at);
  return out;
}

void applyShotScriptInput(const wink::v1::ShotScriptInput& script, DbShot& shot) {
  shot.description = script.description();
  shot.camera      = script.camera();
  shot.action      = script.action();
  shot.notes       = script.notes();
  shot.characters.assign(script.characters().begin(), script.characters().end());
  shot.locations.assign(script.locations().begin(), script.locations().end());
  shot.props.assign(script.props().begin(), script.props().end());
  shot.tone          = script.tone();
  shot.visual_style  = script.visual_style();
  shot.time_of_day   = script.time_of_day();
  shot.shot_duration = std::max(0, script.shot_duration());
}

bool hasShotEntityOverrides(const wink::v1::ShotScriptInput& script) {
  return !script.characters().empty() || !script.locations().empty() || !script.props().empty() ||
         !script.tone().empty() || !script.visual_style().empty() || !script.time_of_day().empty();
}

DbFrame frameFromInput(const std::string& scene_id, const wink::v1::FrameInput& input,
                       const std::string& id) {
  DbFrame frame;
  frame.id                 = id;
  frame.scene_id           = scene_id;
  frame.generation_id      = input.generation_id();
  frame.title              = input.title();
  frame.description        = input.description();
  frame.notes              = input.notes();
  frame.image_url          = input.image_url();
  frame.previous_image_url = input.previous_image_url();
  frame.author             = input.author();
  frame.metadata           = input.metadata();
  return frame;
}

DbFrame frameFromInput(const wink::v1::FrameInput& input) {
  DbFrame frame;
  frame.generation_id      = input.generation_id();
  frame.title              = input.title();
  frame.description        = input.description();
  frame.notes              = input.notes();
  frame.image_url          = input.image_url();
  frame.previous_image_url = input.previous_image_url();
  frame.author             = input.author();
  frame.metadata           = input.metadata();
  return frame;
}

std::string scenesPreviewJson(const DbTask& task, const std::vector<DbScene>& scenes) {
  std::ostringstream llm;
  llm << "{";
  llm << "\"task_id\":\"" << json_escape(task.id) << "\",";
  llm << "\"scenes\":[";
  for (size_t i = 0; i < scenes.size(); ++i) {
    if (i)
      llm << ",";
    llm << "{\"id\":\"" << json_escape(scenes[i].id) << "\",\"title\":\"" << json_escape(scenes[i].title)
        << "\"}";
  }
  llm << "]}";
  return llm.str();
}

}  // namespace task_service
