#pragma once

#include <string>

struct ParseJobPayload {
  std::string taskId;
  std::string jobId;
  std::string bucket;
  std::string objectKey;
  std::string contentType;
  long long   createdAtMs = 0;
  long long   deadlineMs  = 0;
  int         attempt     = 0;
};

bool enqueueParseJob(const ParseJobPayload& payload);
