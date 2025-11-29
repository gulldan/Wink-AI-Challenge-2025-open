#include "NotificationUtils.h"

#include <cstddef>    // for size_t
#include <exception>  // for exception
#include <optional>   // for optional
#include <ostream>    // for basic_ostream, operator<<
#include <vector>     // for vector

#include "../../Db.h"
#include "../../Logger.h"
#include "IdUtils.h"
#include "TaskServiceConstants.h"

namespace task_service {
namespace {

std::string extract_scene_id_from_metadata(const std::string& metadata) {
  auto pos = metadata.find("\"scene_id\"");
  if (pos == std::string::npos)
    return "";
  pos = metadata.find("\"", pos + 10);
  if (pos == std::string::npos)
    return "";
  std::size_t start = pos + 1;
  auto        end   = metadata.find("\"", start);
  if (end == std::string::npos)
    return "";
  return metadata.substr(start, end - start);
}

std::string extract_scene_title_from_metadata(const std::string& metadata) {
  auto pos = metadata.find("\"scene_title\"");
  if (pos == std::string::npos)
    return "";
  pos = metadata.find("\"", pos + 14);
  if (pos == std::string::npos)
    return "";
  std::size_t start = pos + 1;
  auto        end   = metadata.find("\"", start);
  if (end == std::string::npos)
    return "";
  return metadata.substr(start, end - start);
}

std::string get_scene_info_for_notification(const std::string& scene_id, const std::string& metadata) {
  std::string scene_title = extract_scene_title_from_metadata(metadata);
  if (scene_title.empty() && !scene_id.empty()) {
    try {
      auto scene = db::get_scene(scene_id);
      if (scene)
        scene_title = scene->title;
    } catch (const std::exception& e) {
      LOG_WARN("Failed to get scene for notification scene_id=" << scene_id << " error=" << e.what());
    }
  }

  std::string result;
  if (!scene_title.empty()) {
    std::string display_title = scene_title;
    if (display_title.length() > 50) {
      display_title.resize(47);
      display_title += "...";
    }
    result = " · Сцена: \"" + display_title + "\"";
  }

  if (!scene_id.empty() && (metadata.find("\"quality\"") != std::string::npos)) {
    try {
      auto shots = db::list_shots(scene_id);
      if (!shots.empty())
        result += " · Кадров: " + std::to_string(shots.size());
    } catch (const std::exception&) {
      // Optional info
    }
  }
  return result;
}

std::string job_type_to_string(int job_type) {
  switch (job_type) {
    case kJobTypeParse:
      return "Парсинг документа";
    case kJobTypeStoryboard:
      return "Генерация раскадровки";
    case kJobTypeImageSketch:
      return "Генерация эскизов";
    case kJobTypeImageColor:
      return "Генерация цветных кадров";
    case kJobTypeImageFinal:
      return "Генерация финальных кадров";
    case kJobTypeExport:
      return "Экспорт сцен";
    default:
      return "Задача";
  }
}

std::string make_user_friendly_error(const std::string& technical_error) {
  if (technical_error.find("JSON") != std::string::npos ||
      technical_error.find("json") != std::string::npos ||
      technical_error.find("parse") != std::string::npos) {
    if (technical_error.find("Unterminated string") != std::string::npos ||
        technical_error.find("unterminated") != std::string::npos)
      return "Ошибка обработки ответа от сервера. Попробуйте повторить запрос.";
    if (technical_error.find("not valid JSON") != std::string::npos ||
        technical_error.find("invalid JSON") != std::string::npos)
      return "Сервер вернул некорректный ответ. Попробуйте повторить запрос.";
    return "Ошибка обработки данных. Попробуйте повторить запрос.";
  }
  if (technical_error.find("timeout") != std::string::npos ||
      technical_error.find("Timeout") != std::string::npos ||
      technical_error.find("504") != std::string::npos)
    return "Запрос занял слишком много времени. Попробуйте повторить позже.";
  if (technical_error.find("connection") != std::string::npos ||
      technical_error.find("Connection") != std::string::npos ||
      technical_error.find("network") != std::string::npos)
    return "Ошибка подключения к серверу. Проверьте соединение и попробуйте снова.";
  if (technical_error.find("LLM") != std::string::npos || technical_error.find("llm") != std::string::npos)
    return "Сервис генерации временно недоступен. Попробуйте позже.";
  if (technical_error.length() > 100 || technical_error.find("ERROR:") != std::string::npos ||
      technical_error.find("error:") != std::string::npos)
    return "Произошла ошибка при выполнении задачи. Попробуйте повторить запрос.";
  return technical_error;
}

}  // namespace

void create_notification_for_job(const std::string& job_id, int job_status, int job_type,
                                 const std::string& task_id, const std::string& metadata,
                                 const std::string& error_message) {
  try {
    DbNotification notification;
    notification.id               = new_id();
    notification.user_id          = "";
    notification.related_job_id   = job_id;
    notification.related_task_id  = task_id;
    notification.related_scene_id = extract_scene_id_from_metadata(metadata);
    notification.metadata         = metadata;

    const std::string job_type_name = job_type_to_string(job_type);
    const std::string scene_info = get_scene_info_for_notification(notification.related_scene_id, metadata);

    if (job_status == kJobStatusPending) {
      notification.type    = "job_progress";
      notification.title   = job_type_name + " поставлена в очередь" + scene_info;
      notification.message = "Задача ожидает выполнения";
      db::upsert_job_notification(notification);
    } else if (job_status == kJobStatusRunning) {
      notification.type    = "job_progress";
      notification.title   = job_type_name + " выполняется" + scene_info;
      notification.message = "Задача находится в процессе выполнения";
      db::upsert_job_notification(notification);
    } else if (job_status == kJobStatusSucceeded) {
      db::delete_job_progress_notifications(job_id);
      notification.type    = "job_completed";
      notification.title   = job_type_name + " завершена" + scene_info;
      notification.message = "Задача успешно выполнена";
      db::insert_notification(notification);
    } else if (job_status == kJobStatusFailed) {
      db::delete_job_progress_notifications(job_id);
      notification.type    = "job_failed";
      notification.title   = job_type_name + " завершилась с ошибкой" + scene_info;
      notification.message = error_message.empty() ? "Произошла ошибка при выполнении задачи"
                                                   : make_user_friendly_error(error_message);
      db::insert_notification(notification);
    } else {
      return;
    }

    LOG_DEBUG("Created/updated notification for job " << job_id << " status=" << job_status
                                                      << " type=" << notification.type);
  } catch (const std::exception& e) {
    LOG_WARN("Failed to create notification for job " << job_id << ": " << e.what());
  }
}

}  // namespace task_service
