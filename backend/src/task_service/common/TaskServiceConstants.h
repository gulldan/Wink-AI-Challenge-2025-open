#pragma once

#include <cstddef>

namespace task_service {

constexpr int kJobTypeParse        = 1;
constexpr int kJobTypeStoryboard   = 2;
constexpr int kJobTypeImageSketch  = 3;
constexpr int kJobTypeImageColor   = 4;
constexpr int kJobTypeImageFinal   = 5;
constexpr int kJobTypeEditFrame    = 6;
constexpr int kJobTypeAnimateFrame = 7;
constexpr int kJobTypeExport       = 8;

// Aliases for frame job types
constexpr int kFrameJobTypeEdit    = kJobTypeEditFrame;
constexpr int kFrameJobTypeAnimate = kJobTypeAnimateFrame;

constexpr int kJobStatusPending   = 1;
constexpr int kJobStatusRunning   = 2;
constexpr int kJobStatusSucceeded = 3;
constexpr int kJobStatusFailed    = 4;

// Frame job status constants
constexpr int kFrameJobStatusPending   = 1;
constexpr int kFrameJobStatusRunning   = 2;
constexpr int kFrameJobStatusSucceeded = 3;
constexpr int kFrameJobStatusFailed    = 4;

constexpr int kExportJobStatusPending   = 1;
constexpr int kExportJobStatusRunning   = 2;
constexpr int kExportJobStatusSucceeded = 3;
constexpr int kExportJobStatusFailed    = 4;
constexpr int kExportJobStatusExpired   = 5;

// Task listing constants
constexpr std::size_t kListTasksDefaultLimit = 50;
constexpr std::size_t kListTasksMaxLimit     = 1000;

}  // namespace task_service
