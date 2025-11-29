#include "ExportUtils.h"

#include <aws/core/Aws.h>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <system_error>

#include "../../AppConfig.h"
#include "IdUtils.h"
#include "ProtoUtils.h"
#include "export/ExportUtilsPlaceholders.h"

namespace fs = std::filesystem;

namespace task_service {
namespace {

using export_utils::pdf_escape;
using export_utils::PDF_PLACEHOLDER;
using export_utils::PNG_1x1;
using export_utils::PNG_BUNDLE_ZIP;
using export_utils::safe_filename;
using export_utils::ZIP_PLACEHOLDER;

// Placeholder constants and utility functions moved to ExportUtilsPlaceholders

bool downloadStorageObject(MinioS3Adapter& s3, const std::string& bucket, const std::string& key,
                           std::string& outBytes) {
  const auto& cfg = config::get();
  fs::path    baseDir =
      cfg.limits.uploadsDir.empty() ? fs::temp_directory_path() : fs::path(cfg.limits.uploadsDir);
  std::error_code ec;
  fs::create_directories(baseDir, ec);
  std::string tmpName = "dl-" + new_id() + ".bin";
  fs::path    tmpPath = baseDir / tmpName;
  if (!s3.getObject(bucket, key, Aws::String(tmpPath.string().c_str())))
    return false;
  std::ifstream in(tmpPath, std::ios::binary);
  if (!in.is_open())
    return false;
  outBytes.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  in.close();
  fs::remove(tmpPath, ec);
  return true;
}

std::string buildManifestJson(const DbTask& task, const std::vector<FrameExportContext>& frames) {
  std::ostringstream json;
  json << "{";
  json << "\"task_id\":\"" << json_escape(task.id) << "\",";
  json << "\"task_filename\":\"" << json_escape(task.filename) << "\",";
  json << "\"frames\":[";
  for (std::size_t i = 0; i < frames.size(); ++i) {
    if (i)
      json << ",";
    const auto& ctx = frames[i];
    json << "{";
    json << "\"frame_id\":\"" << json_escape(ctx.frame.id) << "\",";
    json << "\"scene_id\":\"" << json_escape(ctx.frame.scene_id) << "\",";
    json << "\"scene_title\":\"" << json_escape(ctx.scene ? ctx.scene->title : "") << "\",";
    json << "\"title\":\"" << json_escape(ctx.frame.title) << "\",";
    json << "\"description\":\"" << json_escape(ctx.frame.description) << "\",";
    json << "\"notes\":\"" << json_escape(ctx.frame.notes) << "\",";
    json << "\"image_file\":\"" << json_escape("frames/" + ctx.filename) << "\",";
    json << "\"comments\":[";
    for (std::size_t c = 0; c < ctx.comments.size(); ++c) {
      if (c)
        json << ",";
      const auto& comment = ctx.comments[c];
      json << "{";
      json << "\"id\":\"" << json_escape(comment.id) << "\",";
      json << "\"author\":\"" << json_escape(comment.author) << "\",";
      json << "\"message\":\"" << json_escape(comment.message) << "\",";
      json << "\"created_at\":\"" << json_escape(comment.created_at) << "\"";
      json << "}";
    }
    json << "]";
    json << "}";
  }
  json << "]";
  json << "}";
  return json.str();
}

void ensureImageBytes(FrameExportContext& ctx, MinioS3Adapter& s3, const std::string& bucket) {
  if (ctx.storage_key.empty()) {
    ctx.image_bytes.assign(reinterpret_cast<const char*>(PNG_1x1),
                           reinterpret_cast<const char*>(PNG_1x1) + 68);
    return;
  }
  std::string bytes;
  if (!downloadStorageObject(s3, bucket, ctx.storage_key, bytes)) {
    ctx.image_bytes.assign(reinterpret_cast<const char*>(PNG_1x1),
                           reinterpret_cast<const char*>(PNG_1x1) + 68);
    return;
  }
  ctx.image_bytes = std::move(bytes);
}

struct ZipEntry {
  std::string name;
  std::string data;
  uint32_t    crc    = 0;
  uint32_t    offset = 0;
};

class ZipBuilder {
 public:
  void addFile(const std::string& name, const std::string& content) {
    ZipEntry entry;
    entry.name = name;
    entry.data = content;
    entry.crc  = crc32(content);
    entries_.push_back(std::move(entry));
  }

  std::string finish() {
    std::string out;
    std::string centralDirectory;
    centralDirectory.reserve(entries_.size() * 64);

    for (auto& entry : entries_) {
      if (entry.data.size() > std::numeric_limits<uint32_t>::max())
        throw std::runtime_error("zip entry too large");

      entry.offset = static_cast<uint32_t>(out.size());
      write_u32(out, 0x04034B50);
      write_u16(out, 0x0014);
      write_u16(out, 0x0000);
      write_u16(out, 0x0008);
      write_u16(out, 0x0000);
      write_u32(out, entry.crc);
      write_u32(out, static_cast<uint32_t>(entry.data.size()));
      write_u32(out, static_cast<uint32_t>(entry.data.size()));
      write_u16(out, static_cast<uint16_t>(entry.name.size()));
      write_u16(out, 0);
      out.append(entry.name);
      out.append(entry.data);

      write_u32(centralDirectory, 0x02014B50);
      write_u16(centralDirectory, 0x0014);
      write_u16(centralDirectory, 0x0014);
      write_u16(centralDirectory, 0x0000);
      write_u16(centralDirectory, 0x0008);
      write_u32(centralDirectory, entry.crc);
      write_u32(centralDirectory, static_cast<uint32_t>(entry.data.size()));
      write_u32(centralDirectory, static_cast<uint32_t>(entry.data.size()));
      write_u16(centralDirectory, static_cast<uint16_t>(entry.name.size()));
      write_u16(centralDirectory, 0);
      write_u16(centralDirectory, 0);
      write_u16(centralDirectory, 0);
      write_u32(centralDirectory, 0);
      write_u32(centralDirectory, entry.offset);
      centralDirectory.append(entry.name);
    }

    uint32_t cdSize   = static_cast<uint32_t>(centralDirectory.size());
    uint32_t cdOffset = static_cast<uint32_t>(out.size());
    out.append(centralDirectory);
    write_u32(out, 0x06054B50);
    write_u16(out, 0);
    write_u16(out, 0);
    write_u16(out, static_cast<uint16_t>(entries_.size()));
    write_u16(out, static_cast<uint16_t>(entries_.size()));
    write_u32(out, cdSize);
    write_u32(out, cdOffset);
    write_u16(out, 0);
    return out;
  }

 private:
  std::vector<ZipEntry> entries_;

  static uint32_t crc32(const std::string& data) {
    uint32_t crc = 0xFFFFFFFF;
    for (char c : data) {
      crc ^= static_cast<unsigned char>(c);
      for (int i = 0; i < 8; ++i) {
        if (crc & 1)
          crc = (crc >> 1) ^ 0xEDB88320;
        else
          crc >>= 1;
      }
    }
    return ~crc;
  }

  static void write_u16(std::string& out, uint16_t v) {
    out.push_back(static_cast<char>(v & 0xFF));
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
  }

  static void write_u32(std::string& out, uint32_t v) {
    out.push_back(static_cast<char>(v & 0xFF));
    out.push_back(static_cast<char>((v >> 8) & 0xFF));
    out.push_back(static_cast<char>((v >> 16) & 0xFF));
    out.push_back(static_cast<char>((v >> 24) & 0xFF));
  }
};

std::string buildPdfDocument(const DbTask& task, const std::vector<FrameExportContext>& frames) {
  struct PdfObject {
    int         id;
    std::string body;
  };

  std::vector<PdfObject> objects;
  objects.reserve(frames.size() * 2 + 4);
  int       nextId    = 1;
  const int catalogId = nextId++;
  const int pagesId   = nextId++;
  const int fontId    = nextId++;

  std::vector<int> pageIds;
  std::vector<int> contentIds;
  pageIds.reserve(frames.size());
  contentIds.reserve(frames.size());

  for (std::size_t i = 0; i < frames.size(); ++i) {
    pageIds.push_back(nextId++);
    contentIds.push_back(nextId++);
  }

  PdfObject catalog;
  catalog.id = catalogId;
  std::ostringstream catalogBody;
  catalogBody << "<< /Type /Catalog /Pages " << pagesId << " 0 R >>";
  catalog.body = catalogBody.str();
  objects.push_back(std::move(catalog));

  PdfObject pages;
  pages.id = pagesId;
  std::ostringstream pagesBody;
  pagesBody << "<< /Type /Pages /Count " << frames.size() << " /Kids [";
  for (int pageId : pageIds) pagesBody << pageId << " 0 R ";
  pagesBody << "] >>";
  pages.body = pagesBody.str();
  objects.push_back(std::move(pages));

  PdfObject font;
  font.id   = fontId;
  font.body = "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>";
  objects.push_back(std::move(font));

  for (std::size_t i = 0; i < frames.size(); ++i) {
    const auto& ctx = frames[i];
    PdfObject   content;
    content.id = contentIds[i];
    std::ostringstream contentBody;
    contentBody << "<< /Length ";
    std::ostringstream textStream;
    textStream << "BT\n/F1 12 Tf\n50 750 Td\n(" << export_utils::pdf_escape(task.filename) << ") Tj\n";
    textStream << "0 -20 Td\n(" << export_utils::pdf_escape(ctx.scene ? ctx.scene->title : "") << ") Tj\n";
    textStream << "0 -20 Td\n(" << export_utils::pdf_escape(ctx.frame.title) << ") Tj\n";
    if (!ctx.frame.description.empty())
      textStream << "0 -15 Td\n(" << export_utils::pdf_escape(ctx.frame.description) << ") Tj\n";
    if (!ctx.frame.notes.empty())
      textStream << "0 -15 Td\n(" << export_utils::pdf_escape(ctx.frame.notes) << ") Tj\n";
    if (!ctx.comments.empty()) {
      textStream << "0 -15 Td\n(Комментарии:) Tj\n";
      for (const auto& comment : ctx.comments)
        textStream << "0 -12 Td\n(" << export_utils::pdf_escape(comment.author + ": " + comment.message)
                   << ") Tj\n";
    }
    textStream << "ET";
    std::string text = textStream.str();
    contentBody << text.size() << " >>\nstream\n" << text << "\nendstream";
    content.body = contentBody.str();
    objects.push_back(std::move(content));

    PdfObject page;
    page.id = pageIds[i];
    std::ostringstream pageBody;
    pageBody << "<< /Type /Page /Parent " << pagesId << " 0 R /Resources << /Font << /F1 " << fontId
             << " 0 R >> >> /MediaBox [0 0 595 842] /Contents " << contentIds[i] << " 0 R >>";
    page.body = pageBody.str();
    objects.push_back(std::move(page));
  }

  std::vector<int>   offsets;
  std::ostringstream pdf;
  pdf << "%PDF-1.4\n";
  for (const auto& obj : objects) {
    offsets.push_back(static_cast<int>(pdf.str().size()));
    pdf << obj.id << " 0 obj\n" << obj.body << "\nendobj\n";
  }
  int xrefOffset = static_cast<int>(pdf.str().size());
  pdf << "xref\n0 " << (objects.size() + 1) << "\n0000000000 65535 f \n";
  for (int offset : offsets) pdf << std::setfill('0') << std::setw(10) << offset << " 00000 n \n";
  pdf << "trailer\n<< /Size " << (objects.size() + 1) << " /Root " << catalogId << " 0 R >>\n";
  pdf << "startxref\n" << xrefOffset << "\n%%EOF";
  return pdf.str();
}

std::vector<DbFrame> selectFrames(const DbTask& task, const ExportSelection& selection,
                                  SceneCache& sceneCache, uint32_t maxFramesHint) {
  std::vector<DbFrame> frames;
  uint32_t             limit = maxFramesHint ? maxFramesHint : std::numeric_limits<uint32_t>::max();
  if (selection.max_frames > 0)
    limit = std::min(limit, selection.max_frames);
  if (limit == 0)
    limit = 1;

  if (!selection.frame_ids.empty()) {
    auto fetched = db::list_frames_by_ids(selection.frame_ids);
    for (auto& frame : fetched) {
      if (!sceneCache.fetch(frame.scene_id, task))
        continue;
      frames.emplace_back(std::move(frame));
      if (frames.size() >= limit)
        break;
    }
    return frames;
  }

  if (!selection.scene_id.empty()) {
    auto scenePtr = sceneCache.fetch(selection.scene_id, task);
    if (!scenePtr)
      return frames;
    auto sceneFrames = db::list_frames(selection.scene_id);
    for (auto& frame : sceneFrames) {
      frames.emplace_back(std::move(frame));
      if (frames.size() >= limit)
        break;
    }
    return frames;
  }

  if (!selection.include_all_scenes)
    return frames;

  for (const auto& scenePtr : sceneCache.ordered) {
    auto sceneFrames = db::list_frames(scenePtr->id);
    for (auto& frame : sceneFrames) {
      frames.emplace_back(std::move(frame));
      if (frames.size() >= limit)
        return frames;
    }
  }
  return frames;
}

std::vector<FrameExportContext> buildFrameContexts(
    const DbTask& task, const std::vector<DbFrame>& frames, SceneCache& sceneCache,
    const std::unordered_map<std::string, DbGeneration>& generationMap) {
  std::vector<FrameExportContext> contexts;
  contexts.reserve(frames.size());
  std::size_t idx = 0;
  for (const auto& frame : frames) {
    const DbScene* scene = sceneCache.fetch(frame.scene_id, task);
    if (!scene)
      continue;

    FrameExportContext ctx;
    ctx.frame    = frame;
    ctx.scene    = scene;
    ctx.filename = export_utils::safe_filename("frame-" + std::to_string(++idx) + ".png");
    if (!frame.generation_id.empty()) {
      auto genIt = generationMap.find(frame.generation_id);
      if (genIt != generationMap.end())
        ctx.storage_key = genIt->second.storage_key;
      else if (auto gen = db::get_generation(frame.generation_id))
        ctx.storage_key = gen->storage_key;
    }
    ctx.comments = db::list_frame_comments(frame.id);
    contexts.emplace_back(std::move(ctx));
  }
  return contexts;
}

std::string exportFormatToString(wink::v1::ExportFormat format) {
  switch (format) {
    case wink::v1::EXPORT_FORMAT_PDF:
      return "pdf";
    case wink::v1::EXPORT_FORMAT_ZIP:
      return "zip";
    case wink::v1::EXPORT_FORMAT_PNG_BUNDLE:
      return "png_bundle";
    default:
      return "unknown";
  }
}

std::string exportScopeToString(wink::v1::ExportScope scope) {
  switch (scope) {
    case wink::v1::EXPORT_SCOPE_TASK:
      return "task";
    case wink::v1::EXPORT_SCOPE_SCENE:
      return "scene";
    case wink::v1::EXPORT_SCOPE_SELECTED_FRAMES:
      return "selected";
    default:
      return "unknown";
  }
}

std::string qualityLevelToString(wink::v1::QualityLevel quality) {
  switch (quality) {
    case wink::v1::QUALITY_GREAT:
      return "QUALITY_GREAT";
    case wink::v1::QUALITY_OK:
      return "QUALITY_OK";
    case wink::v1::QUALITY_BAD:
      return "QUALITY_BAD";
    case wink::v1::QUALITY_UNSET:
      return "QUALITY_UNSET";
    default:
      return "QUALITY_UNKNOWN";
  }
}

template <typename Fn>
void appendField(std::ostringstream& out, bool& first, Fn&& writer) {
  if (!first)
    out << ",";
  writer();
  first = false;
}

void appendStringArray(std::ostringstream& out, const char* key, const std::vector<std::string>& values) {
  out << "\"" << key << "\":[";
  for (std::size_t i = 0; i < values.size(); ++i) {
    if (i)
      out << ",";
    out << "\"" << json_escape(values[i]) << "\"";
  }
  out << "]";
}

bool uploadPlaceholderObject(MinioS3Adapter& s3, const std::string& bucket, const std::string& key,
                             const unsigned char* data, std::size_t dataSize, const std::string& contentType,
                             std::string& outUrl) {
  std::error_code ec;
  const auto&     cfg = config::get();
  fs::path        baseDir =
      cfg.limits.uploadsDir.empty() ? fs::temp_directory_path() : fs::path(cfg.limits.uploadsDir);
  fs::create_directories(baseDir, ec);
  fs::path tmp = baseDir / ("artifact-" + new_id());
  {
    std::ofstream f(tmp, std::ios::binary);
    f.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(dataSize));
  }
  bool ok = s3.putObject(bucket, key.c_str(), tmp.string().c_str(), contentType);
  fs::remove(tmp, ec);
  if (!ok)
    return false;
  outUrl = s3.presignGetUrl(bucket, key, 3600);
  return true;
}

bool uploadPdfExport(const DbExportJob& job, MinioS3Adapter& s3, const std::string& bucket,
                     const std::string& key, std::string& outUrl) {
  std::ostringstream content;
  content << export_utils::PDF_PLACEHOLDER;
  content << "% job_id: " << job.id << "\n";
  if (!job.scene_id.empty())
    content << "% scene_id: " << job.scene_id << "\n";
  if (!job.frame_ids.empty()) {
    content << "% frames: ";
    for (std::size_t i = 0; i < job.frame_ids.size(); ++i) {
      if (i)
        content << ",";
      content << job.frame_ids[i];
    }
    content << "\n";
  }
  const auto data = content.str();
  return uploadPlaceholderObject(s3, bucket, key, reinterpret_cast<const unsigned char*>(data.data()),
                                 data.size(), "application/pdf", outUrl);
}

bool uploadZipExport(MinioS3Adapter& s3, const std::string& bucket, const std::string& key,
                     std::string& outUrl) {
  return uploadPlaceholderObject(s3, bucket, key, export_utils::ZIP_PLACEHOLDER, 118, "application/zip",
                                 outUrl);
}

bool uploadPngBundleExport(MinioS3Adapter& s3, const std::string& bucket, const std::string& key,
                           std::string& outUrl) {
  return uploadPlaceholderObject(s3, bucket, key, export_utils::PNG_BUNDLE_ZIP, 364, "application/zip",
                                 outUrl);
}

}  // namespace

std::unordered_map<std::string, DbGeneration> buildGenerationMap(const DbTask& task) {
  std::unordered_map<std::string, DbGeneration> out;
  auto                                          gens = db::list_generations(task.id);
  out.reserve(gens.size());
  for (auto& gen : gens) out.emplace(gen.id, std::move(gen));
  return out;
}

ExportSelection buildSelectionForJob(const DbExportJob& job) {
  ExportSelection selection;
  selection.frame_ids = job.frame_ids;
  selection.scene_id  = job.scene_id;
  auto scope          = static_cast<wink::v1::ExportScope>(job.scope);
  switch (scope) {
    case wink::v1::EXPORT_SCOPE_TASK:
      selection.scene_id.clear();
      selection.include_all_scenes = true;
      break;
    case wink::v1::EXPORT_SCOPE_SCENE:
    case wink::v1::EXPORT_SCOPE_SELECTED_FRAMES:
      selection.include_all_scenes = false;
      break;
    default:
      selection.include_all_scenes = selection.frame_ids.empty() && selection.scene_id.empty();
      break;
  }
  return selection;
}

bool buildExportArtifact(const DbTask& task, SceneCache& sceneCache,
                         const std::unordered_map<std::string, DbGeneration>& generationMap,
                         const ExportSelection& selection, wink::v1::ExportFormat format, uint32_t frameLimit,
                         MinioS3Adapter* s3, const std::string& bucket, ExportArtifact& out,
                         std::string& error) {
  auto frames = selectFrames(task, selection, sceneCache, frameLimit);
  if (frames.empty()) {
    error = "no frames to export";
    return false;
  }
  auto contexts = buildFrameContexts(task, frames, sceneCache, generationMap);
  if (contexts.empty()) {
    error = "frames unavailable";
    return false;
  }

  auto effectiveFormat = format == wink::v1::EXPORT_FORMAT_UNKNOWN ? wink::v1::EXPORT_FORMAT_PDF : format;
  if (effectiveFormat == wink::v1::EXPORT_FORMAT_PDF) {
    out.frames      = std::move(contexts);
    out.data        = buildPdfDocument(task, out.frames);
    out.extension   = ".pdf";
    out.contentType = "application/pdf";
    return true;
  }

  ZipBuilder zip;
  out.frames = std::move(contexts);
  zip.addFile("manifest.json", buildManifestJson(task, out.frames));

  const bool includeImages = (effectiveFormat == wink::v1::EXPORT_FORMAT_PNG_BUNDLE);
  if (includeImages) {
    if (!s3) {
      error = "storage unavailable";
      return false;
    }
    for (auto& ctx : out.frames) {
      ensureImageBytes(ctx, *s3, bucket);
      zip.addFile("frames/" + ctx.filename, ctx.image_bytes);
    }
  }

  out.data        = zip.finish();
  out.extension   = ".zip";
  out.contentType = "application/zip";
  return true;
}

std::string buildExportMetadata(const DbTask& task, const DbExportJob& job, const DbScene* scene) {
  std::ostringstream out;
  out << "{";
  bool first = true;
  appendField(out, first, [&] { out << "\"task_id\":\"" << json_escape(task.id) << "\""; });
  if (scene) {
    appendField(out, first, [&] { out << "\"scene_id\":\"" << json_escape(scene->id) << "\""; });
    appendField(out, first, [&] { out << "\"scene_title\":\"" << json_escape(scene->title) << "\""; });
  } else if (!job.scene_id.empty()) {
    appendField(out, first, [&] { out << "\"scene_id\":\"" << json_escape(job.scene_id) << "\""; });
  }
  appendField(out, first, [&] {
    out << "\"format\":\"" << exportFormatToString(static_cast<wink::v1::ExportFormat>(job.format)) << "\"";
  });
  appendField(out, first, [&] {
    out << "\"scope\":\"" << exportScopeToString(static_cast<wink::v1::ExportScope>(job.scope)) << "\"";
  });
  appendField(out, first, [&] {
    out << "\"quality\":\"" << qualityLevelToString(static_cast<wink::v1::QualityLevel>(job.quality)) << "\"";
  });
  if (!job.frame_ids.empty())
    appendField(out, first, [&] { appendStringArray(out, "frame_ids", job.frame_ids); });
  appendField(out, first, [&] { out << "\"job_id\":\"" << json_escape(job.id) << "\""; });
  out << "}";
  return out.str();
}

std::string exportObjectKey(const DbExportJob& job, const std::string& extension) {
  std::string key = "exports/" + job.task_id + "/";
  if (!job.scene_id.empty())
    key += job.scene_id + "/";
  return key + job.id + extension;
}

}  // namespace task_service
