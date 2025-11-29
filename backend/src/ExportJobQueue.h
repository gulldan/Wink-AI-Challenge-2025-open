#pragma once

#include <string>

struct ExportJobPayload {
  std::string jobId;
};

bool enqueueExportJob(const ExportJobPayload& payload);
