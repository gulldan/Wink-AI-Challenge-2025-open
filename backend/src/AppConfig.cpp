#include "AppConfig.h"

#include <cstdlib>
#include <string_view>

namespace config {
namespace {

App g_app;

std::string env(const char* key, std::string_view default_value = "") {
  if (const char* value = std::getenv(key))
    return std::string(value);
  return std::string(default_value);
}

std::string normalizeEndpoint(std::string value) {
  while (value.size() > 1 && value.back() == '/') value.pop_back();
  return value;
}

uint64_t env_u64(const char* key, uint64_t def) {
  if (const char* value = std::getenv(key))
    return strtoull(value, nullptr, 10);
  return def;
}

uint32_t env_u32(const char* key, uint32_t def) {
  if (const char* value = std::getenv(key))
    return static_cast<uint32_t>(strtoul(value, nullptr, 10));
  return def;
}

int env_int(const char* key, int def) {
  if (const char* value = std::getenv(key))
    return std::atoi(value);
  return def;
}

long env_long(const char* key, long def) {
  if (const char* value = std::getenv(key))
    return strtol(value, nullptr, 10);
  return def;
}

double env_double(const char* key, double def) {
  if (const char* value = std::getenv(key))
    return strtod(value, nullptr);
  return def;
}

}  // namespace

void loadDotenv() {
  g_app.environment   = env("APP_ENV", "dev");
  g_app.grpcPort      = env_int("GRPC_PORT", g_app.grpcPort);
  g_app.publicBaseUrl = env("PUBLIC_BASE_URL", g_app.publicBaseUrl.c_str());

  g_app.database.host            = env("DB_HOST", g_app.database.host.c_str());
  g_app.database.port            = env_int("DB_PORT", g_app.database.port);
  g_app.database.name            = env("DB_NAME", g_app.database.name.c_str());
  g_app.database.user            = env("DB_USER", g_app.database.user.c_str());
  g_app.database.password        = env("DB_PASSWORD", g_app.database.password.c_str());
  g_app.database.applicationName = env("DB_APPNAME", g_app.database.applicationName.c_str());
  g_app.database.poolSize        = env_int("DB_POOL_SIZE", g_app.database.poolSize);

  g_app.minio.endpoint       = normalizeEndpoint(env("MINIO_ENDPOINT", g_app.minio.endpoint.c_str()));
  g_app.minio.publicEndpoint = normalizeEndpoint(env("MINIO_PUBLIC_ENDPOINT", g_app.minio.endpoint.c_str()));
  g_app.minio.accessKey      = env("MINIO_ACCESS_KEY", g_app.minio.accessKey.c_str());
  g_app.minio.secretKey      = env("MINIO_SECRET_KEY", g_app.minio.secretKey.c_str());
  g_app.minio.bucket         = env("MINIO_BUCKET", g_app.minio.bucket.c_str());
  g_app.minio.useSsl         = env("MINIO_USE_SSL", "0") == std::string("1");

  g_app.limits.maxUploadSize        = env_u64("MAX_UPLOAD_SIZE", g_app.limits.maxUploadSize);
  g_app.limits.maxChunkSize         = env_u32("MAX_CHUNK_SIZE", g_app.limits.maxChunkSize);
  g_app.limits.recommendedChunkSize = env_u32("RECOMMENDED_CHUNK_SIZE", g_app.limits.recommendedChunkSize);
  g_app.limits.uploadsDir           = env("UPLOADS_DIR", g_app.limits.uploadsDir.c_str());
  g_app.limits.maxActiveExports     = env_u32("MAX_ACTIVE_EXPORTS", g_app.limits.maxActiveExports);
  g_app.limits.exportTtlSeconds     = env_u32("EXPORT_TTL_SECONDS", g_app.limits.exportTtlSeconds);
  g_app.limits.maxExportFrames      = env_u32("EXPORT_MAX_FRAMES", g_app.limits.maxExportFrames);

  g_app.llm.baseUrl         = env("LLM_BASE_URL", g_app.llm.baseUrl.c_str());
  g_app.llm.apiKey          = env("LLM_API_KEY", g_app.llm.apiKey.c_str());
  g_app.llm.model           = env("LLM_MODEL", g_app.llm.model.c_str());
  g_app.llm.completionsPath = env("LLM_COMPLETIONS_PATH", g_app.llm.completionsPath.c_str());
  g_app.llm.timeoutSeconds  = env_long("LLM_TIMEOUT_SECONDS", g_app.llm.timeoutSeconds);
  g_app.llm.temperature     = env_double("LLM_TEMPERATURE", g_app.llm.temperature);
  g_app.llm.maxTokens       = env_int("LLM_MAX_TOKENS", g_app.llm.maxTokens);
  g_app.llm.storyboardPromptTemplatePath =
      env("LLM_STORYBOARD_PROMPT_TEMPLATE_PATH", g_app.llm.storyboardPromptTemplatePath.c_str());
  g_app.llm.storyboardSystemPromptPath =
      env("LLM_STORYBOARD_SYSTEM_PROMPT_PATH", g_app.llm.storyboardSystemPromptPath.c_str());
  g_app.llm.storyboardSchemaPath = env("LLM_STORYBOARD_SCHEMA_PATH", g_app.llm.storyboardSchemaPath.c_str());

  g_app.redis.host               = env("REDIS_HOST", g_app.redis.host.c_str());
  g_app.redis.port               = env_int("REDIS_PORT", g_app.redis.port);
  g_app.redis.parseStream        = env("REDIS_PARSE_STREAM", g_app.redis.parseStream.c_str());
  g_app.redis.consumerGroup      = env("REDIS_CONSUMER_GROUP", g_app.redis.consumerGroup.c_str());
  g_app.redis.imageStream        = env("REDIS_IMAGE_STREAM", g_app.redis.imageStream.c_str());
  g_app.redis.imageConsumerGroup = env("REDIS_IMAGE_CONSUMER_GROUP", g_app.redis.imageConsumerGroup.c_str());
  g_app.redis.exportStream       = env("REDIS_EXPORT_STREAM", g_app.redis.exportStream.c_str());
  g_app.redis.exportConsumerGroup =
      env("REDIS_EXPORT_CONSUMER_GROUP", g_app.redis.exportConsumerGroup.c_str());

  g_app.metrics.port          = env_int("METRICS_PORT", g_app.metrics.port);
  g_app.workers.parserThreads = env_int("PARSER_WORKER_THREADS", g_app.workers.parserThreads);
  g_app.workers.imageThreads  = env_int("IMAGE_WORKER_THREADS", g_app.workers.imageThreads);
  g_app.workers.exportThreads = env_int("EXPORT_WORKER_THREADS", g_app.workers.exportThreads);

  g_app.mlService.baseUrl = normalizeEndpoint(env("ML_SERVICE_BASE_URL", g_app.mlService.baseUrl.c_str()));
  g_app.mlService.timeoutSeconds = env_long("ML_SERVICE_TIMEOUT_SECONDS", g_app.mlService.timeoutSeconds);
}

const App& get() {
  return g_app;
}

}  // namespace config
