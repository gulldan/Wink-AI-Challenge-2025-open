#include "ParserWorkflow.h"

#include <algorithm>
#include <array>
#include <aws/core/utils/UUID.h>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <regex>
#include <sstream>
#include <string_view>
#include <vector>
#include <wink/v1/task.pb.h>

#include "AppConfig.h"
#include "AwsRuntime.h"
#include "Db.h"
#include "EntityExtractionService.h"
#include "Logger.h"
#include "ParseJobQueue.h"
#include "parser/ParserService.h"

namespace {

ParserService::Config makeParserCfg() {
  const auto&           cfg = config::get();
  ParserService::Config pcfg{
      cfg.minio.endpoint,
      cfg.minio.accessKey,
      cfg.minio.secretKey,
      cfg.minio.useSsl,
      std::getenv("TIKA_URL") ? std::string(std::getenv("TIKA_URL")) : std::string("http://tika:9998"),
      cfg.minio.bucket};
  return pcfg;
}

std::string readTextFileOrThrow(const std::filesystem::path& path) {
  std::ifstream file(path);
  if (!file.is_open()) {
    throw std::runtime_error("Failed to open file: " + path.string());
  }
  std::ostringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

std::optional<std::filesystem::path> findResourceFile(const std::string& filename) {
  namespace fs   = std::filesystem;
  fs::path probe = fs::current_path();
  for (int i = 0; i < 10; ++i) {
    fs::path attempt = probe / "resources" / "storyboard" / filename;
    if (fs::exists(attempt) && fs::is_regular_file(attempt)) {
      return attempt;
    }
    if (!probe.has_parent_path() || probe.parent_path() == probe) {
      break;
    }
    probe = probe.parent_path();
  }
  return std::nullopt;
}

EntityExtractionService::Config makeEntityExtractionCfg() {
  const auto&                     cfg = config::get();
  EntityExtractionService::Config out;
  out.baseUrl         = cfg.llm.baseUrl;
  out.apiKey          = cfg.llm.apiKey;
  out.model           = cfg.llm.model;
  out.completionsPath = cfg.llm.completionsPath;
  out.timeoutSeconds  = cfg.llm.timeoutSeconds;
  out.temperature     = 0.0;  // Deterministic for entity extraction
  out.maxTokens       = cfg.llm.maxTokens > 0 ? cfg.llm.maxTokens : out.maxTokens;

  auto promptPath = findResourceFile("entity_extraction_prompt_template.md");
  auto systemPath = findResourceFile("entity_extraction_system_prompt.txt");
  auto schemaPath = findResourceFile("entity_extraction_schema.json");

  if (!promptPath || !systemPath || !schemaPath) {
    LOG_WARN("Entity extraction resources not found, will use fallback entities");
    return out;  // Return empty config, will be checked later
  }

  out.promptTemplate         = readTextFileOrThrow(*promptPath);
  out.systemPrompt           = readTextFileOrThrow(*systemPath);
  out.structuredOutputSchema = readTextFileOrThrow(*schemaPath);

  return out;
}

std::string make_uuid() {
  aws_runtime::ensure();
  return Aws::Utils::UUID::RandomUUID();
}

constexpr std::size_t kMaxScenesAllowed    = 500;
constexpr std::size_t kMaxShotsPerScene    = 6;
constexpr double      kAverageCharsPerPage = 1800.0;

int64_t now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

int estimatePageCount(long long textLength) {
  if (textLength <= 0)
    return 0;
  double approx = static_cast<double>(textLength) / kAverageCharsPerPage;
  return std::max(1, static_cast<int>(std::round(approx)));
}

std::string_view trim_view(std::string_view value) {
  auto begin = value.begin();
  auto end   = value.end();
  while (begin != end && std::isspace(static_cast<unsigned char>(*begin))) {
    ++begin;
  }
  while (end != begin && std::isspace(static_cast<unsigned char>(*(end - 1)))) {
    --end;
  }
  return value.substr(static_cast<std::size_t>(begin - value.begin()), static_cast<std::size_t>(end - begin));
}

std::string trim_copy(std::string_view value) {
  std::string_view trimmed = trim_view(value);
  return std::string(trimmed.begin(), trimmed.end());
}

std::string normalizeSceneTitle(const std::string& raw) {
  std::string trimmed = trim_copy(raw);
  if (trimmed.empty())
    return trimmed;

  std::string collapsed;
  collapsed.reserve(trimmed.size());
  bool lastSpace = false;
  for (unsigned char ch : trimmed) {
    if (std::isspace(ch)) {
      if (!lastSpace)
        collapsed.push_back(' ');
      lastSpace = true;
    } else {
      collapsed.push_back(static_cast<char>(ch));
      lastSpace = false;
    }
  }
  while (!collapsed.empty() && collapsed.front() == ' ') collapsed.erase(collapsed.begin());
  while (!collapsed.empty() && collapsed.back() == ' ') collapsed.pop_back();
  if (collapsed.empty())
    return collapsed;

  static const std::regex trailingDigitsRegex(R"((.+?)\s+(\d{1,4})$)");
  std::smatch             tail;
  if (std::regex_match(collapsed, tail, trailingDigitsRegex)) {
    std::string       candidate  = trim_copy(tail[1].str());
    const std::string digits     = tail[2].str();
    const bool candidateHasAlpha = std::any_of(candidate.begin(), candidate.end(), [](unsigned char c) {
      return std::isalpha(c) || (c >= 0x80) || c == '.' || c == '-' || c == '/' || c == '\\';
    });
    if (candidateHasAlpha) {
      collapsed = std::move(candidate);
    }
  }

  return collapsed;
}

bool containsSceneKeyword(const std::string& value) {
  return value.find("ИНТ") != std::string::npos || value.find("Инт") != std::string::npos ||
         value.find("инт") != std::string::npos || value.find("НАТ") != std::string::npos ||
         value.find("Нат") != std::string::npos || value.find("нат") != std::string::npos ||
         value.find("EXT") != std::string::npos || value.find("ext") != std::string::npos ||
         value.find("Int") != std::string::npos || value.find("INT") != std::string::npos ||
         value.find("int") != std::string::npos || value.find("Nat") != std::string::npos ||
         value.find("nat") != std::string::npos;
}

struct SceneDraft {
  std::string title;
  std::string body;
};

std::vector<std::string> splitIntoSentences(const std::string& text, std::size_t maxSentences) {
  std::vector<std::string> sentences;
  sentences.reserve(std::min<std::size_t>(maxSentences, 8));

  std::string current;
  current.reserve(256);
  auto flush = [&]() {
    std::string trimmed = trim_copy(current);
    if (!trimmed.empty()) {
      sentences.emplace_back(std::move(trimmed));
    }
    current.clear();
  };

  std::size_t consecutiveNewlines = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    char ch = text[i];
    current.push_back(ch);

    if (ch == '\r') {
      continue;
    }

    if (ch == '\n') {
      ++consecutiveNewlines;
      if (consecutiveNewlines >= 2) {
        flush();
        consecutiveNewlines = 0;
        if (sentences.size() >= maxSentences)
          break;
      }
      continue;
    } else {
      consecutiveNewlines = 0;
    }

    if (ch == '.' || ch == '!' || ch == '?') {
      bool isEllipsis = (ch == '.' && i + 2 < text.size() && text[i + 1] == '.' && text[i + 2] == '.');
      if (isEllipsis) {
        continue;
      }

      std::size_t j = i + 1;
      while (j < text.size() && std::isspace(static_cast<unsigned char>(text[j])) && text[j] != '\n') {
        ++j;
      }

      if (j >= text.size() || text[j] == '\n' || std::isupper(static_cast<unsigned char>(text[j]))) {
        flush();
        if (sentences.size() >= maxSentences)
          break;
      }
    }
  }

  if (!current.empty() && sentences.size() < maxSentences) {
    flush();
  }

  if (sentences.empty() && !text.empty()) {
    sentences.emplace_back(trim_copy(text));
  }

  if (sentences.size() > maxSentences) {
    sentences.resize(maxSentences);
  }

  return sentences;
}

std::vector<SceneDraft> extractScenes(const std::string& text, std::size_t requestedMaxScenes) {
  std::size_t maxScenes = std::clamp<std::size_t>(requestedMaxScenes, 1, kMaxScenesAllowed);
  std::regex  headerRegex(R"(^\s*(?:scene|сцена)\s*(?:№|#)?\s*(\d{1,4})?(?:[.:,;\-\u2014\u2013\—\s]+)?(.*)$)",
                          std::regex::icase);
  std::regex  numberedRegex(R"(^\s*(\d+)\.\s*(.+)$)", std::regex::icase);
  std::regex  whitespaceNumberRegex(R"(^\s*(\d{1,4})\s+(.*)$)");

  std::istringstream      stream(text);
  std::string             line;
  SceneDraft              current;
  std::vector<SceneDraft> scenes;
  scenes.reserve(std::min<std::size_t>(64, maxScenes));
  std::size_t fallbackIndex = 1;

  auto finalize = [&]() {
    std::string body = trim_copy(current.body);
    if (!body.empty()) {
      SceneDraft draft;
      draft.body        = std::move(body);
      std::string title = trim_copy(current.title);
      if (title.empty()) {
        title = "Scene " + std::to_string(fallbackIndex);
      }
      draft.title = std::move(title);
      scenes.emplace_back(std::move(draft));
      ++fallbackIndex;
    }
    current = {};
  };

  while (std::getline(stream, line)) {
    std::string trimmed = trim_copy(line);
    if (trimmed.empty()) {
      if (!current.body.empty() && current.body.back() != '\n') {
        current.body.push_back('\n');
      }
      continue;
    }

    if (trimmed.rfind("--", 0) == 0) {
      finalize();
      current.title.clear();
      continue;
    }

    std::smatch match;
    if (std::regex_match(trimmed, match, headerRegex)) {
      finalize();
      if (match.size() >= 3 && match[2].matched) {
        current.title = normalizeSceneTitle(match[2].str());
      } else if (match.size() >= 2 && match[1].matched) {
        current.title = "Scene " + match[1].str();
      } else {
        current.title.clear();
      }
      continue;
    } else if (std::regex_match(trimmed, match, numberedRegex)) {
      std::string candidate = normalizeSceneTitle(match[2].str());
      if (containsSceneKeyword(candidate)) {
        finalize();
        if (!candidate.empty()) {
          current.title = candidate;
        } else if (match.size() >= 2 && match[1].matched) {
          current.title = "Scene " + match[1].str();
        } else {
          current.title.clear();
        }
        continue;
      }
    } else {
      std::smatch numberSceneMatch;
      if (std::regex_match(trimmed, numberSceneMatch, whitespaceNumberRegex)) {
        std::string candidate = normalizeSceneTitle(numberSceneMatch[2].str());
        if (containsSceneKeyword(candidate)) {
          finalize();
          if (!candidate.empty()) {
            current.title = candidate;
          } else {
            current.title = "Scene " + numberSceneMatch[1].str();
          }
          continue;
        }
      }
    }

    if (!current.body.empty() && current.body.back() != '\n') {
      current.body.push_back('\n');
    }
    current.body.append(trimmed);
  }
  finalize();

  if (!scenes.empty()) {
    if (scenes.size() > maxScenes) {
      scenes.resize(maxScenes);
    }
    return scenes;
  }

  std::vector<std::string> paragraphs;
  paragraphs.reserve(64);
  std::istringstream paragraphStream(text);
  std::string        paragraphLine;
  std::string        paragraph;
  while (std::getline(paragraphStream, paragraphLine)) {
    std::string trimmedParagraph = trim_copy(paragraphLine);
    if (trimmedParagraph.empty()) {
      if (!paragraph.empty()) {
        paragraphs.emplace_back(std::move(paragraph));
        paragraph.clear();
      }
      continue;
    }
    if (!paragraph.empty())
      paragraph.append(" ");
    paragraph.append(trimmedParagraph);
  }
  if (!paragraph.empty()) {
    paragraphs.emplace_back(std::move(paragraph));
  }

  if (paragraphs.empty()) {
    return scenes;
  }

  std::size_t targetScenes = std::min<std::size_t>(maxScenes, paragraphs.size());
  std::size_t chunkSize    = std::max<std::size_t>(1, (paragraphs.size() + targetScenes - 1) / targetScenes);

  std::size_t idx = 0;
  while (idx < paragraphs.size() && scenes.size() < maxScenes) {
    SceneDraft draft;
    draft.title = "Scene " + std::to_string(fallbackIndex++);
    std::string body;
    for (std::size_t i = 0; i < chunkSize && idx < paragraphs.size(); ++i, ++idx) {
      if (!body.empty())
        body.append("\n");
      body.append(paragraphs[idx]);
    }
    draft.body = std::move(body);
    scenes.emplace_back(std::move(draft));
  }

  return scenes;
}

}  // namespace

namespace parser_workflow {

bool Process(const ParseJobPayload& payload) {
  auto taskOpt = db::get_task(payload.taskId);
  if (!taskOpt) {
    LOG_WARN("ParserWorker: task not found id=" << payload.taskId);
    return false;
  }
  auto existing = db::list_scenes(payload.taskId);
  if (!existing.empty()) {
    LOG_INFO("ParserWorker: task already has " << existing.size() << " scenes, skipping");
    return true;
  }

  ParseOutcome outcome;
  const auto   parseStartedAtMs = now_ms();
  db::set_parse_started_at(taskOpt->id, parseStartedAtMs);
  try {
    ParserService              svc(makeParserCfg());
    std::optional<std::string> contentType;
    if (!payload.contentType.empty())
      contentType = payload.contentType;
    outcome = svc.ParseAndStore(payload.bucket, payload.objectKey, contentType);
  } catch (const std::exception& ex) {
    LOG_ERROR("ParserWorker: ParseAndStore failed task_id=" << payload.taskId << " error=" << ex.what());
    throw;
  }

  if (outcome.text_utf8.empty()) {
    LOG_ERROR("ParserWorker: parsed text is empty task_id=" << payload.taskId);
    return false;
  }

  auto drafts = extractScenes(outcome.text_utf8, kMaxScenesAllowed);
  if (drafts.empty()) {
    LOG_ERROR("ParserWorker: no scene candidates task_id=" << payload.taskId);
    return false;
  }

  db::delete_task_content(taskOpt->id);

  // Try to initialize EntityExtractionService
  std::unique_ptr<EntityExtractionService> entityExtractor;
  bool                                     useEntityExtraction = false;
  try {
    auto entityCfg = makeEntityExtractionCfg();
    if (!entityCfg.baseUrl.empty() && !entityCfg.promptTemplate.empty()) {
      entityExtractor     = std::make_unique<EntityExtractionService>(entityCfg);
      useEntityExtraction = true;
      LOG_INFO("ParserWorker: EntityExtractionService initialized for task_id=" << taskOpt->id);
    } else {
      LOG_WARN("ParserWorker: EntityExtractionService not configured, using fallback entities");
    }
  } catch (const std::exception& ex) {
    LOG_WARN("ParserWorker: Failed to initialize EntityExtractionService: " << ex.what()
                                                                            << ", using fallback entities");
  }

  std::vector<DbScene> scenes;
  scenes.reserve(drafts.size());

  for (std::size_t i = 0; i < drafts.size(); ++i) {
    DbScene scene;
    scene.id      = make_uuid();
    scene.task_id = taskOpt->id;
    scene.title   = drafts[i].title;
    scene.text    = drafts[i].body;
    scene.index   = static_cast<uint32_t>(i);
    scene.quality = 0;

    // Default fallback entities
    scene.tone         = "neutral";
    scene.visual_style = "storyboard";
    scene.time_of_day  = "day";
    scene.characters   = {};
    scene.locations    = {};
    scene.props        = {};

    // Try to extract entities via LLM
    if (useEntityExtraction && entityExtractor) {
      try {
        auto result = entityExtractor->Extract(drafts[i].body);
        if (result.success) {
          scene.characters = result.entities.characters;
          scene.locations  = result.entities.locations;
          scene.props      = result.entities.props;
          scene.tone       = result.entities.tone.empty() ? "neutral" : result.entities.tone;
          scene.visual_style =
              result.entities.visualStyle.empty() ? "storyboard" : result.entities.visualStyle;
          scene.time_of_day = result.entities.timeOfDay.empty() ? "day" : result.entities.timeOfDay;
          LOG_INFO("ParserWorker: Extracted entities for scene "
                   << i + 1 << "/" << drafts.size() << " chars=" << scene.characters.size()
                   << " locs=" << scene.locations.size() << " tone=" << scene.tone);
        } else {
          LOG_WARN("ParserWorker: Entity extraction failed for scene " << i + 1 << ": " << result.errorMessage
                                                                       << ", using fallback");
        }
      } catch (const std::exception& ex) {
        LOG_WARN("ParserWorker: Entity extraction exception for scene " << i + 1 << ": " << ex.what()
                                                                        << ", using fallback");
      }
    }

    scenes.emplace_back(scene);
  }

  db::insert_scenes(scenes);
  if (!scenes.empty()) {
    db::set_selected_scene(taskOpt->id, scenes.front().id);
  }
  db::set_task_status(taskOpt->id, static_cast<int>(wink::v1::STATUS_PARSED));
  const auto   parseFinishedAtMs = now_ms();
  const auto   durationMs = static_cast<int>(std::max<long long>(0, parseFinishedAtMs - parseStartedAtMs));
  const int    pageCount  = estimatePageCount(outcome.text_length);
  const double durationMinutes = durationMs > 0 ? static_cast<double>(durationMs) / 60000.0 : 0.0;
  const double pagesPerMinute  = durationMinutes > 0 ? pageCount / durationMinutes : 0.0;
  db::set_parse_stats(taskOpt->id, parseFinishedAtMs, durationMs, pageCount, pagesPerMinute,
                      outcome.source_encoding);
  LOG_INFO("ParserWorker: stored scenes task_id=" << taskOpt->id << " scenes=" << scenes.size()
                                                  << " text_bytes=" << outcome.text_length);
  LOG_INFO("ParserWorker: parse metrics task_id="
           << taskOpt->id << " duration_ms=" << durationMs << " page_count=" << pageCount
           << " pages_per_min=" << pagesPerMinute << " encoding=" << outcome.source_encoding);
  return true;
}

}  // namespace parser_workflow
