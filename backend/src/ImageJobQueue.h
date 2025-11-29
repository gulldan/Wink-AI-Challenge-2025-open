#pragma once

#include <string>
#include <vector>

struct ImageJobPayload {
  std::string              jobId;
  std::string              taskId;
  std::string              sceneId;
  int                      quality = 0;
  std::string              style;
  std::vector<std::string> shotIds;
  bool                     regenerateExisting = false;
  int                      width              = 0;
  int                      height             = 0;
  int                      numInferenceSteps  = 0;
  double                   trueCfgScale       = 0.0;
  std::string              negativePrompt;
  int                      seed = -1;
};

bool enqueueImageJob(const ImageJobPayload& payload);
