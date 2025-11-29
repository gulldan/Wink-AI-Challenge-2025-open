#pragma once

#include <cstdint>
#include <string>

namespace config {

struct Database {
  std::string host;
  std::string name;
  std::string user;
  std::string password;
  std::string applicationName;
  int         port     = 5432;
  int         poolSize = 4;
};

struct Minio {
  std::string endpoint;
  std::string publicEndpoint;
  std::string accessKey;
  std::string secretKey;
  std::string bucket = "documents";
  bool        useSsl = false;
};

struct Limits {
  uint64_t    maxUploadSize        = 512ull * 1024 * 1024;
  uint32_t    maxChunkSize         = 8u * 1024 * 1024;
  uint32_t    recommendedChunkSize = 2u * 1024 * 1024;
  std::string uploadsDir           = "/tmp/wink-uploads";
  uint32_t    maxActiveExports     = 5;
  uint32_t    exportTtlSeconds     = 3600;
  uint32_t    maxExportFrames      = 200;
};

struct Llm {
  std::string baseUrl;
  std::string apiKey;
  std::string model;
  std::string completionsPath;
  long        timeoutSeconds               = 0;
  double      temperature                  = 0.0;
  int         maxTokens                    = 2048;
  std::string storyboardPromptTemplatePath = "resources/storyboard/prompt_template.md";
  std::string storyboardSystemPromptPath   = "resources/storyboard/system_prompt.txt";
  std::string storyboardSchemaPath         = "resources/storyboard/structured_output_schema.json";
};

struct Redis {
  std::string host                = "redis";
  int         port                = 6379;
  std::string parseStream         = "parse_jobs";
  std::string consumerGroup       = "parser-workers";
  std::string imageStream         = "image_jobs";
  std::string imageConsumerGroup  = "image-workers";
  std::string exportStream        = "export_jobs";
  std::string exportConsumerGroup = "export-workers";
};

struct MetricsConfig {
  int port = 9102;
};

struct WorkerConfig {
  int parserThreads = 1;
  int imageThreads  = 1;
  int exportThreads = 1;
};

struct MLService {
  std::string baseUrl        = "http://ml-service:8000";
  long        timeoutSeconds = 120;
};

struct App {
  std::string   environment   = "dev";
  int           grpcPort      = 50051;
  std::string   publicBaseUrl = "/";
  Database      database;
  Minio         minio;
  Limits        limits;
  Llm           llm;
  Redis         redis;
  MetricsConfig metrics;
  WorkerConfig  workers;
  MLService     mlService;
};

void       loadDotenv();
const App& get();

}  // namespace config
