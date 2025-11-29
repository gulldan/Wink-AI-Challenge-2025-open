#pragma once

#include <string>

namespace task_service {

void create_notification_for_job(const std::string& job_id, int job_status, int job_type,
                                 const std::string& task_id, const std::string& metadata,
                                 const std::string& error_message = "");

}  // namespace task_service
