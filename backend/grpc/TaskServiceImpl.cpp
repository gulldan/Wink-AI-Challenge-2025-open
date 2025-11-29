#include "TaskServiceImpl.h"

#include "../src/task_service/ExportService.h"
#include "../src/task_service/FrameJobService.h"
#include "../src/task_service/FrameService.h"
#include "../src/task_service/GenerationService.h"
#include "../src/task_service/JobService.h"
#include "../src/task_service/NotificationService.h"
#include "../src/task_service/SceneService.h"
#include "../src/task_service/TaskService.h"
#include "task_service/TaskServiceCommon.h"

using ::grpc::Status;
using ::grpc::StatusCode;
namespace fs = std::filesystem;
using namespace task_service;

TaskServiceImpl::TaskServiceImpl() {
  db::init();
}

#include "TaskServiceWorkers.inc"
#include "task_service/TaskServiceExports.inc"
#include "task_service/TaskServiceFrameJobs.inc"
#include "task_service/TaskServiceFrames.inc"
#include "task_service/TaskServiceGenerations.inc"
#include "task_service/TaskServiceJobs.inc"
#include "task_service/TaskServiceNotifications.inc"
#include "task_service/TaskServiceScenes.inc"
#include "task_service/TaskServiceTasks.inc"
