#include <string>

#include "../../../grpc/task_service/TaskServiceCommon.h"
#include "../GenerationService.h"

using ::grpc::Status;
using ::grpc::StatusCode;

namespace task_service::generation {

Status GetGenerations(::grpc::ServerContext*, const wink::v1::GetGenerationsRequest* in,
                      wink::v1::GetGenerationsReply* out) {
  try {
    LOG_INFO("GetGenerations task_id=" << in->task_id());
    auto task = db::get_task(in->task_id());
    if (!task || !task->deleted_at.empty())
      return Status(StatusCode::NOT_FOUND, "task not found");
    auto v = db::list_generations(in->task_id());
    for (auto& g : v) *out->add_items() = toProto(g);
    return Status::OK;
  } catch (const std::exception& e) {
    LOG_ERROR(std::string("GetGenerations failed: ") + e.what());
    return Status(StatusCode::INTERNAL, e.what());
  } catch (...) {
    LOG_ERROR("GetGenerations failed: unknown error");
    return Status(StatusCode::INTERNAL, "unknown error");
  }
}

}  // namespace task_service::generation
