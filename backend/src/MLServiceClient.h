#pragma once

#include <string>
#include <vector>

#include "utils/HttpClient.h"

class MLServiceClient {
 public:
  struct Config {
    std::string baseUrl;
    long        timeoutSeconds = 60;
  };

  struct GenerateRequest {
    std::string prompt;
    std::string style;  // Style name from ML-service (e.g., "film_noir", "cyberpunk")
    std::string negativePrompt;
    int         numInferenceSteps = 20;
    float       trueCfgScale      = 5.0f;
    int         width             = 1024;
    int         height            = 1024;
    int         seed              = -1;  // -1 for random
  };

  struct EditRequest {
    std::vector<unsigned char> baseImageData;  // Raw image bytes (PNG format)
    std::string                prompt;
    std::string                negativePrompt;
    int                        numImages         = 1;
    int                        numInferenceSteps = 20;
    float                      trueCfgScale      = 5.0f;
    int                        seed              = -1;
  };

  struct AngleRequest {
    std::vector<unsigned char> baseImageData;  // Raw image bytes (PNG format)
    std::string                prompt;
    int                        rotateDeg    = 0;  // Positive = left, negative = right
    int                        moveForward  = 0;  // >5 = close-up, >=1 = move forward
    int                        verticalTilt = 0;  // <=-1 = top-down, >=1 = low-angle
    std::string                negativePrompt;
    int                        numImages         = 1;
    int                        numInferenceSteps = 20;
    float                      trueCfgScale      = 5.0f;
    float                      loraWeight        = 1.0f;
    int                        seed              = -1;
  };

  struct Result {
    bool                     success;
    std::string              errorMessage;
    std::vector<std::string> imagesBase64;  // Base64-encoded PNG images
    int                      width;
    int                      height;
    std::vector<int>         seeds;
  };

  struct StyleInfo {
    std::string id;
    std::string label;
    std::string prompt;
  };

  struct QualityProfile {
    std::string id;
    std::string label;
    std::string description;
    int         width             = 0;
    int         height            = 0;
    int         numInferenceSteps = 0;
    double      trueCfgScale      = 0.0;
  };

  struct ProfileBundle {
    std::vector<StyleInfo>      styles;
    std::vector<QualityProfile> qualities;
  };

  explicit MLServiceClient(Config cfg);

  Result                 Generate(const GenerateRequest& request) const;
  Result                 Edit(const EditRequest& request) const;
  Result                 Angle(const AngleRequest& request) const;
  std::vector<StyleInfo> ListStyles() const;
  ProfileBundle          ListProfiles() const;

  // Health check
  bool IsHealthy() const;

 private:
  Config                    cfg_;
  mutable utils::HttpClient httpClient_;  // HTTP client for requests
};
