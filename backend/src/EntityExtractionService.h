#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "utils/HttpClient.h"

class EntityExtractionService {
 public:
  struct Config {
    std::string baseUrl;
    std::string apiKey;
    std::string model;
    std::string completionsPath;
    long        timeoutSeconds = 0;
    double      temperature    = 0.0;
    int         maxTokens      = 1024;
    std::string promptTemplate;
    std::string systemPrompt;
    std::string structuredOutputSchema;
  };

  struct ExtractedEntities {
    std::vector<std::string> characters;
    std::vector<std::string> locations;
    std::vector<std::string> props;
    std::string              tone;
    std::string              visualStyle;
    std::string              timeOfDay;
  };

  struct Result {
    ExtractedEntities entities;
    std::string       prompt;
    std::string       rawResponse;
    bool              success;
    std::string       errorMessage;
  };

  explicit EntityExtractionService(Config cfg);
  Result Extract(const std::string& sceneText) const;

 private:
  Config                    cfg_;
  mutable utils::HttpClient httpClient_;  // HTTP client for requests
};
