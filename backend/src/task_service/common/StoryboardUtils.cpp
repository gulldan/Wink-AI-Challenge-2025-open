#include "StoryboardUtils.h"

#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>

#include "../../AppConfig.h"
#include "../../Logger.h"

namespace fs = std::filesystem;

namespace task_service {
namespace {

std::optional<fs::path> findStoryboardResource(const std::string& raw) {
  if (raw.empty())
    return std::nullopt;

  fs::path candidate(raw);
  if (candidate.is_absolute()) {
    if (fs::exists(candidate) && fs::is_regular_file(candidate))
      return candidate;
    return std::nullopt;
  }

  fs::path probe = fs::current_path();
  for (int i = 0; i < 10; ++i) {
    fs::path attempt = probe / candidate;
    if (fs::exists(attempt) && fs::is_regular_file(attempt))
      return attempt;
    if (!probe.has_parent_path() || probe.parent_path() == probe)
      break;
    probe = probe.parent_path();
  }

  if (fs::exists(candidate) && fs::is_regular_file(candidate))
    return candidate;

  return std::nullopt;
}

fs::path resolveStoryboardResourcePath(const std::string& configured, const std::string& fallback) {
  if (auto configuredPath = findStoryboardResource(configured))
    return configuredPath->lexically_normal();
  if (!configured.empty())
    throw std::runtime_error("Storyboard resource not found at path: " + configured);

  if (auto fallbackPath = findStoryboardResource(fallback))
    return fallbackPath->lexically_normal();

  throw std::runtime_error(
      "Storyboard resource not found. Provide LLM_STORYBOARD_* paths or place file at: " + fallback);
}

std::string readTextFileOrThrow(const fs::path& path) {
  std::ifstream file(path);
  if (!file.is_open())
    throw std::runtime_error("Failed to open storyboard resource: " + path.string());
  std::ostringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

}  // namespace

LlmRequestSemaphore::LlmRequestSemaphore(int maxConcurrent) : maxConcurrent_(maxConcurrent), current_(0) {}

void LlmRequestSemaphore::acquire() {
  std::unique_lock<std::mutex> lock(mutex_);
  while (current_ >= maxConcurrent_) cv_.wait(lock);
  current_++;
  LOG_DEBUG("LlmRequestSemaphore: acquired slot, current=" << current_ << "/" << maxConcurrent_);
}

void LlmRequestSemaphore::release() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (current_ > 0) {
    current_--;
    LOG_DEBUG("LlmRequestSemaphore: released slot, current=" << current_ << "/" << maxConcurrent_);
    cv_.notify_one();
  }
}

LlmSemaphoreGuard::LlmSemaphoreGuard(LlmRequestSemaphore& sem) : sem_(sem) {
  sem_.acquire();
}

LlmSemaphoreGuard::~LlmSemaphoreGuard() {
  sem_.release();
}

LlmRequestSemaphore g_llmSemaphore(2);

StoryboardService::Config makeStoryboardCfg() {
  const auto&               cfg = config::get();
  StoryboardService::Config out;
  out.baseUrl         = cfg.llm.baseUrl;
  out.apiKey          = cfg.llm.apiKey;
  out.model           = cfg.llm.model;
  out.completionsPath = cfg.llm.completionsPath;
  out.timeoutSeconds  = cfg.llm.timeoutSeconds;
  out.temperature     = cfg.llm.temperature;
  out.maxTokens       = cfg.llm.maxTokens;

  const fs::path promptTemplatePath = resolveStoryboardResourcePath(
      cfg.llm.storyboardPromptTemplatePath, "resources/storyboard/prompt_template.md");
  const fs::path systemPromptPath = resolveStoryboardResourcePath(cfg.llm.storyboardSystemPromptPath,
                                                                  "resources/storyboard/system_prompt.txt");
  const fs::path schemaPath       = resolveStoryboardResourcePath(
      cfg.llm.storyboardSchemaPath, "resources/storyboard/structured_output_schema.json");

  out.promptTemplate         = readTextFileOrThrow(promptTemplatePath);
  out.systemPrompt           = readTextFileOrThrow(systemPromptPath);
  out.structuredOutputSchema = readTextFileOrThrow(schemaPath);

  if (out.promptTemplate.empty())
    throw std::runtime_error("Storyboard prompt template at " + promptTemplatePath.string() + " is empty");
  if (out.systemPrompt.empty())
    throw std::runtime_error("Storyboard system prompt at " + systemPromptPath.string() + " is empty");
  if (out.structuredOutputSchema.empty())
    throw std::runtime_error("Storyboard structured_output schema at " + schemaPath.string() + " is empty");

  return out;
}

}  // namespace task_service
