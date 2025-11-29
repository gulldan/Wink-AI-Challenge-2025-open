#include "Db.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <mutex>
#include <pqxx/pqxx>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "AppConfig.h"
#include "Logger.h"
#include "db/DbHelpers.inc"

namespace db {
#include "db/DbExports.inc"
#include "db/DbFrameJobs.inc"
#include "db/DbFrames.inc"
#include "db/DbGenerations.inc"
#include "db/DbInit.inc"
#include "db/DbJobs.inc"
#include "db/DbNotifications.inc"
#include "db/DbScenes.inc"
#include "db/DbShots.inc"
#include "db/DbTasks.inc"
}  // namespace db
