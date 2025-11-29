#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "utils/HttpClient.h"

class StoryboardService {
 public:
  struct Config {
    std::string baseUrl;
    std::string apiKey;
    std::string model;
    std::string completionsPath;
    long        timeoutSeconds = 0;
    double      temperature    = 0.0;
    int         maxTokens      = 2048;
    std::string promptTemplate;
    std::string systemPrompt;
    std::string structuredOutputSchema;
  };

  struct Request {
    std::string              sceneText;
    std::string              sceneTitle;
    std::vector<std::string> visualTone;
    std::vector<std::string> keyMoments;
    std::vector<std::string> characters;
    std::vector<std::string> locations;
    std::vector<std::string> props;
    std::string              tone;
    std::string              visualStyle;
    std::string              timeOfDay;
    uint32_t                 desiredShots = 0;
  };

  struct Result {
    std::vector<std::string> storyboardJson;
    std::string              prompt;
    std::string              rawResponse;
  };

  explicit StoryboardService(Config cfg);
  Result Generate(const Request& request) const;

 private:
  Config                    cfg_;
  mutable utils::HttpClient httpClient_;  // HTTP client for requests
};
