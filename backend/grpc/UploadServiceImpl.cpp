#include "UploadServiceImpl.h"

#include <array>
#include <aws/core/utils/UUID.h>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <grpcpp/grpcpp.h>
#include <iomanip>

#include "../minio/MinioS3.h"
#include "../src/AppConfig.h"
#include "../src/AwsRuntime.h"
#include "../src/Db.h"
#include "../src/Logger.h"
#define OPENSSL_API_COMPAT 0x10100000L
#include <openssl/sha.h>
#include <sstream>
#include <wink/v1/upload.grpc.pb.h>

using ::grpc::Status;
using ::grpc::StatusCode;
namespace fs = std::filesystem;

static std::string make_uuid() {
  aws_runtime::ensure();
  return Aws::Utils::UUID::RandomUUID();
}

static std::unique_ptr<MinioS3Adapter> makeS3() {
  const auto& cfg = config::get();
  return std::make_unique<MinioS3Adapter>(cfg.minio.endpoint, cfg.minio.publicEndpoint, cfg.minio.accessKey,
                                          cfg.minio.secretKey, cfg.minio.useSsl);
}

static bool ensure_dir_safe(const fs::path& p) {
  if (p.empty()) {
    LOG_ERROR("upload dir path empty");
    return false;
  }
  std::error_code ec;
  fs::create_directories(p, ec);
  if (ec) {
    LOG_ERROR("failed to create dir " << p << " error=" << ec.message());
    return false;
  }
  return true;
}

namespace {
bool compute_sha256(const std::string& path, std::string& outHex) {
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open())
    return false;
  SHA256_CTX ctx;
  if (SHA256_Init(&ctx) != 1)
    return false;
  std::array<char, 1 << 15> buffer;
  while (in.good()) {
    in.read(buffer.data(), buffer.size());
    std::streamsize n = in.gcount();
    if (n > 0) {
      if (SHA256_Update(&ctx, buffer.data(), static_cast<std::size_t>(n)) != 1)
        return false;
    }
  }
  unsigned char hash[SHA256_DIGEST_LENGTH];
  if (SHA256_Final(hash, &ctx) != 1)
    return false;
  std::ostringstream oss;
  oss << std::hex << std::setfill('0');
  for (unsigned char b : hash) oss << std::setw(2) << static_cast<int>(b);
  outHex = oss.str();
  return true;
}

bool decode_utf8(const std::string& input, size_t& index, uint32_t& cp) {
  unsigned char c = static_cast<unsigned char>(input[index]);
  if (c < 0x80) {
    cp = c;
    ++index;
    return true;
  }
  size_t remaining = input.size() - index;
  if ((c & 0xE0) == 0xC0 && remaining >= 2) {
    cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(input[index + 1]) & 0x3F);
    index += 2;
    return true;
  }
  if ((c & 0xF0) == 0xE0 && remaining >= 3) {
    cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(input[index + 1]) & 0x3F) << 6) |
         (static_cast<unsigned char>(input[index + 2]) & 0x3F);
    index += 3;
    return true;
  }
  if ((c & 0xF8) == 0xF0 && remaining >= 4) {
    cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(input[index + 1]) & 0x3F) << 12) |
         ((static_cast<unsigned char>(input[index + 2]) & 0x3F) << 6) |
         (static_cast<unsigned char>(input[index + 3]) & 0x3F);
    index += 4;
    return true;
  }
  ++index;
  return false;
}

std::string transliterate(uint32_t cp) {
  switch (cp) {
    case 0x0410:
    case 0x0430:
      return "a";
    case 0x0411:
    case 0x0431:
      return "b";
    case 0x0412:
    case 0x0432:
      return "v";
    case 0x0413:
    case 0x0433:
      return "g";
    case 0x0414:
    case 0x0434:
      return "d";
    case 0x0415:
    case 0x0435:
      return "e";
    case 0x0401:
    case 0x0451:
      return "e";
    case 0x0416:
    case 0x0436:
      return "zh";
    case 0x0417:
    case 0x0437:
      return "z";
    case 0x0418:
    case 0x0438:
      return "i";
    case 0x0419:
    case 0x0439:
      return "y";
    case 0x041A:
    case 0x043A:
      return "k";
    case 0x041B:
    case 0x043B:
      return "l";
    case 0x041C:
    case 0x043C:
      return "m";
    case 0x041D:
    case 0x043D:
      return "n";
    case 0x041E:
    case 0x043E:
      return "o";
    case 0x041F:
    case 0x043F:
      return "p";
    case 0x0420:
    case 0x0440:
      return "r";
    case 0x0421:
    case 0x0441:
      return "s";
    case 0x0422:
    case 0x0442:
      return "t";
    case 0x0423:
    case 0x0443:
      return "u";
    case 0x0424:
    case 0x0444:
      return "f";
    case 0x0425:
    case 0x0445:
      return "h";
    case 0x0426:
    case 0x0446:
      return "ts";
    case 0x0427:
    case 0x0447:
      return "ch";
    case 0x0428:
    case 0x0448:
      return "sh";
    case 0x0429:
    case 0x0449:
      return "sch";
    case 0x042A:
    case 0x044A:
      return "";
    case 0x042B:
    case 0x044B:
      return "y";
    case 0x042C:
    case 0x044C:
      return "";
    case 0x042D:
    case 0x044D:
      return "e";
    case 0x042E:
    case 0x044E:
      return "yu";
    case 0x042F:
    case 0x044F:
      return "ya";
    default:
      return "";
  }
}

}  // namespace

static std::string sanitize_filename(const std::string& name) {
  std::string out;
  out.reserve(name.size());
  size_t idx = 0;
  while (idx < name.size()) {
    uint32_t cp   = 0;
    size_t   prev = idx;
    if (!decode_utf8(name, idx, cp)) {
      out.push_back('_');
      continue;
    }
    if (cp < 0x80) {
      char c = static_cast<char>(cp);
      if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' ||
          c == '|') {
        out.push_back('_');
      } else if (std::isspace(static_cast<unsigned char>(c))) {
        out.push_back('_');
      } else if (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '_') {
        out.push_back(c);
      } else {
        out.push_back('_');
      }
    } else if (cp >= 0x0400 && cp <= 0x04FF) {
      auto tr = transliterate(cp);
      if (!tr.empty())
        out.append(tr);
    } else {
      out.push_back('_');
    }
  }
  if (out.empty())
    out = "file";
  return out;
}

UploadServiceImpl::UploadServiceImpl() {}

::grpc::Status UploadServiceImpl::Health(::grpc::ServerContext*, const wink::v1::HealthRequest*,
                                         wink::v1::HealthReply* out) {
  out->set_status("ok");
  return Status::OK;
}

::grpc::Status UploadServiceImpl::StartUpload(::grpc::ServerContext*, const wink::v1::StartUploadRequest* in,
                                              wink::v1::StartUploadReply* out) {
  LOG_DEBUG("StartUpload invoked filename=" << in->filename() << " size=" << in->size_bytes());
  const auto& app = config::get();
  if (app.limits.uploadsDir.empty())
    return Status(StatusCode::INTERNAL, "UPLOADS_DIR not configured");
  if (in->size_bytes() > 0 && in->size_bytes() > app.limits.maxUploadSize)
    return Status(StatusCode::RESOURCE_EXHAUSTED, "file too large");

  std::string id  = make_uuid();
  fs::path    dir = fs::path(app.limits.uploadsDir) / id;
  if (!ensure_dir_safe(dir))
    return Status(StatusCode::INTERNAL, "failed to create upload directory");

  UploadSession s;
  s.upload_id         = id;
  s.original_filename = in->filename().empty() ? "file" : in->filename();
  s.filename          = sanitize_filename(s.original_filename);
  s.content_type      = in->content_type();
  s.size_bytes        = in->size_bytes();
  s.meta_dir          = dir.string();
  s.tmp_path          = (dir / "data.bin").string();
  s.written           = 0;

  {
    std::scoped_lock lk(mu_);
    sessions_.emplace(id, s);
  }

  std::ofstream ofs(s.tmp_path, std::ios::binary | std::ios::trunc);
  if (!ofs.is_open() || !ofs.good()) {
    LOG_ERROR("failed to create temp file " << s.tmp_path);
    return Status(StatusCode::INTERNAL, "failed to create temp file");
  }

  out->set_upload_id(id);
  out->set_recommended_chunk_size(app.limits.recommendedChunkSize);
  LOG_INFO("StartUpload ready upload_id=" << id << " tmp=" << s.tmp_path);
  return Status::OK;
}

::grpc::Status UploadServiceImpl::UploadChunk(::grpc::ServerContext*, const wink::v1::UploadChunkRequest* in,
                                              wink::v1::UploadChunkReply* out) {
  const auto& app = config::get();
  if (in->data().size() == 0)
    return Status(StatusCode::INVALID_ARGUMENT, "empty chunk");
  if (in->data().size() > app.limits.maxChunkSize)
    return Status(StatusCode::RESOURCE_EXHAUSTED, "chunk too large");

  UploadSession sess;
  {
    std::scoped_lock lk(mu_);
    auto             it = sessions_.find(in->upload_id());
    if (it == sessions_.end())
      return Status(StatusCode::FAILED_PRECONDITION, "unknown upload_id");
    sess = it->second;
  }

  if (sess.size_bytes > 0 && (in->offset() + in->data().size() > sess.size_bytes))
    return Status(StatusCode::INVALID_ARGUMENT, "chunk exceeds declared size");
  if (sess.size_bytes == 0 && (sess.written + in->data().size() > app.limits.maxUploadSize))
    return Status(StatusCode::RESOURCE_EXHAUSTED, "upload exceeds server max");

  std::fstream fsf(sess.tmp_path, std::ios::binary | std::ios::in | std::ios::out);
  if (!fsf.good()) {
    fsf.open(sess.tmp_path, std::ios::binary | std::ios::out);
    fsf.close();
    fsf.open(sess.tmp_path, std::ios::binary | std::ios::in | std::ios::out);
  }
  if (!fsf.is_open()) {
    LOG_ERROR("cannot open temp file " << sess.tmp_path);
    return Status(StatusCode::INTERNAL, "cannot open temp file");
  }
  fsf.seekp(static_cast<std::streamoff>(in->offset()), std::ios::beg);
  fsf.write(in->data().data(), static_cast<std::streamsize>(in->data().size()));
  if (!fsf.good())
    return Status(StatusCode::INTERNAL, "failed to write chunk");

  uint64_t next = in->offset() + in->data().size();
  {
    std::scoped_lock lk(mu_);
    auto             it = sessions_.find(in->upload_id());
    if (it != sessions_.end() && it->second.written < next)
      it->second.written = next;
  }

  out->set_upload_id(in->upload_id());
  out->set_next_offset(next);
  out->set_completed(false);
  LOG_DEBUG("UploadChunk upload_id=" << in->upload_id() << " next_offset=" << next);
  return Status::OK;
}

::grpc::Status UploadServiceImpl::FinishUpload(::grpc::ServerContext*,
                                               const wink::v1::FinishUploadRequest* in,
                                               wink::v1::UploadResult*              out) {
  UploadSession sess;
  {
    std::scoped_lock lk(mu_);
    auto             it = sessions_.find(in->upload_id());
    if (it == sessions_.end())
      return Status(StatusCode::FAILED_PRECONDITION, "unknown upload_id");
    sess = it->second;
  }

  if (sess.size_bytes > 0 && sess.written != sess.size_bytes)
    return Status(StatusCode::FAILED_PRECONDITION, "uploaded size mismatch");

  std::error_code stat_ec;
  uint64_t        file_size = static_cast<uint64_t>(fs::file_size(sess.tmp_path, stat_ec));
  if (stat_ec) {
    LOG_ERROR("FinishUpload failed to stat file " << sess.tmp_path << " error=" << stat_ec.message());
    return Status(StatusCode::INTERNAL, "failed to stat uploaded file");
  }

  std::string file_hash;
  if (!compute_sha256(sess.tmp_path, file_hash)) {
    LOG_ERROR("FinishUpload failed to hash file upload_id=" << in->upload_id());
    return Status(StatusCode::INTERNAL, "failed to compute file hash");
  }

  if (auto existing = db::find_task_by_hash(file_hash)) {
    LOG_INFO("FinishUpload deduplicated upload_id=" << in->upload_id()
                                                    << " matches task_id=" << existing->id);
    out->Clear();
    out->set_id(existing->id);
    out->set_already_exists(true);
    out->set_existing_task_id(existing->id);
    out->set_existing_scene_count(existing->scene_count);
    out->set_file_hash(file_hash);
    out->set_file_size(static_cast<uint64_t>(file_size));
    out->set_bucket("");
    out->set_source_key("");
    out->set_source_url(existing->source_url);
    out->set_text_preview("");
    out->set_text_length(0);

    std::error_code remove_ec;
    std::filesystem::remove_all(sess.meta_dir, remove_ec);
    {
      std::scoped_lock lk(mu_);
      sessions_.erase(sess.upload_id);
    }
    return Status::OK;
  }

  LOG_INFO("FinishUpload upload_id=" << in->upload_id() << " bytes=" << sess.written);
  auto              s3     = makeS3();
  const auto&       app    = config::get();
  const std::string bucket = app.minio.bucket;
  if (!s3->ensureBucket(bucket))
    return Status(StatusCode::INTERNAL, "failed to ensure bucket");
  std::string key = sess.upload_id + "/" + sess.filename;
  bool        ok =
      s3->putObject(bucket, Aws::String(key.c_str()), Aws::String(sess.tmp_path.c_str()), sess.content_type);
  if (!ok)
    return Status(StatusCode::INTERNAL, "failed to put object to s3");

  const std::string db_filename = sess.original_filename.empty() ? sess.filename : sess.original_filename;
  auto              source_url  = s3->presignGetUrl(bucket, key, 3600);
  DbTask            t{sess.upload_id, db_filename, sess.content_type, source_url, "", 1};
  t.file_hash = file_hash;
  t.file_size = static_cast<uint64_t>(file_size);
  try {
    db::upsert_task(t);
  } catch (const std::exception& ex) {
    LOG_ERROR(std::string("db::upsert_task failed: ") + ex.what());
    return Status(StatusCode::INTERNAL, "database error");
  }

  out->set_id(sess.upload_id);
  out->set_bucket(bucket);
  out->set_source_key(key);
  out->set_parsed_key("");
  out->set_source_url(source_url);
  out->set_parsed_url("");
  out->set_text_preview("");
  out->set_text_length(0);
  out->set_already_exists(false);
  out->set_existing_task_id("");
  out->set_existing_scene_count(0);
  out->set_file_hash(file_hash);
  out->set_file_size(static_cast<uint64_t>(file_size));

  std::error_code cleanup_ec;
  fs::remove_all(sess.meta_dir, cleanup_ec);
  {
    std::scoped_lock lk(mu_);
    sessions_.erase(sess.upload_id);
  }
  LOG_INFO("FinishUpload stored object bucket=" << bucket << " key=" << key);
  return Status::OK;
}

::grpc::Status UploadServiceImpl::AbortUpload(::grpc::ServerContext*, const wink::v1::AbortUploadRequest* in,
                                              wink::v1::AbortUploadReply* out) {
  UploadSession sess;
  {
    std::scoped_lock lk(mu_);
    auto             it = sessions_.find(in->upload_id());
    if (it == sessions_.end())
      return Status(StatusCode::FAILED_PRECONDITION, "unknown upload_id");
    sess = it->second;
    sessions_.erase(it);
  }
  std::error_code ec;
  fs::remove_all(sess.meta_dir, ec);
  out->set_upload_id(in->upload_id());
  out->set_aborted(true);
  LOG_INFO("AbortUpload upload_id=" << in->upload_id());
  return Status::OK;
}

::grpc::Status UploadServiceImpl::UploadDocument(::grpc::ServerContext*,
                                                 ::grpc::ServerReader<wink::v1::UploadChunkStream>* reader,
                                                 wink::v1::UploadResult*                            out) {
  wink::v1::UploadChunkStream chunk;
  std::string                 original_filename = "file";
  std::string                 storage_filename  = sanitize_filename(original_filename);
  std::string                 content_type;
  uint64_t                    declared = 0;

  std::string id  = make_uuid();
  const auto& app = config::get();
  if (app.limits.uploadsDir.empty())
    return Status(StatusCode::INTERNAL, "UPLOADS_DIR not configured");
  fs::path dir = fs::path(app.limits.uploadsDir) / id;
  if (!ensure_dir_safe(dir))
    return Status(StatusCode::INTERNAL, "failed to create upload directory");
  std::string   tmp = (dir / "stream.bin").string();
  std::ofstream ofs(tmp, std::ios::binary | std::ios::trunc);
  if (!ofs.good())
    return Status(StatusCode::INTERNAL, "failed to create temp file");

  uint64_t written = 0;
  while (reader->Read(&chunk)) {
    if (!chunk.filename().empty()) {
      original_filename = chunk.filename();
      storage_filename  = sanitize_filename(original_filename);
    }
    if (!chunk.content_type().empty())
      content_type = chunk.content_type();
    if (chunk.size_bytes() > 0)
      declared = chunk.size_bytes();

    if (chunk.data().size() == 0)
      continue;
    if (chunk.data().size() > app.limits.maxChunkSize)
      return Status(StatusCode::RESOURCE_EXHAUSTED, "chunk too large");

    written += chunk.data().size();
    if (declared > 0 && written > declared)
      return Status(StatusCode::INVALID_ARGUMENT, "exceeds declared size");
    if (written > app.limits.maxUploadSize)
      return Status(StatusCode::RESOURCE_EXHAUSTED, "upload exceeds server max");

    ofs.write(chunk.data().data(), static_cast<std::streamsize>(chunk.data().size()));
    if (!ofs.good())
      return Status(StatusCode::INTERNAL, "write failed");
  }
  ofs.close();

  std::error_code stat_ec;
  uint64_t        file_size = static_cast<uint64_t>(fs::file_size(tmp, stat_ec));
  if (stat_ec) {
    LOG_ERROR("UploadDocument failed to stat temp file id=" << id << " error=" << stat_ec.message());
    return Status(StatusCode::INTERNAL, "failed to stat uploaded file");
  }
  std::string file_hash;
  if (!compute_sha256(tmp, file_hash)) {
    LOG_ERROR("UploadDocument failed to hash file id=" << id);
    return Status(StatusCode::INTERNAL, "failed to compute file hash");
  }

  if (auto existing = db::find_task_by_hash(file_hash)) {
    out->Clear();
    out->set_id(existing->id);
    out->set_already_exists(true);
    out->set_existing_task_id(existing->id);
    out->set_existing_scene_count(existing->scene_count);
    out->set_file_hash(file_hash);
    out->set_file_size(file_size);
    out->set_source_url(existing->source_url);
    std::error_code remove_ec;
    fs::remove_all(dir, remove_ec);
    return Status::OK;
  }

  auto              s3     = makeS3();
  const std::string bucket = app.minio.bucket;
  if (!s3->ensureBucket(bucket))
    return Status(StatusCode::INTERNAL, "failed to ensure bucket");
  std::string key = id + "/" + storage_filename;
  bool        ok  = s3->putObject(bucket, Aws::String(key.c_str()), Aws::String(tmp.c_str()), content_type);
  if (!ok)
    return Status(StatusCode::INTERNAL, "failed to put object");

  auto   source_url = s3->presignGetUrl(bucket, key, 3600);
  DbTask t{id, original_filename, content_type, source_url, "", 1};
  t.file_hash = file_hash;
  t.file_size = file_size;
  try {
    db::upsert_task(t);
  } catch (const std::exception& ex) {
    LOG_ERROR("UploadDocument failed to persist task id=" << id << " error=" << ex.what());
    return Status(StatusCode::INTERNAL, "database error");
  }

  out->set_id(id);
  out->set_bucket(bucket);
  out->set_source_key(key);
  out->set_parsed_key("");
  out->set_source_url(source_url);
  out->set_parsed_url("");
  out->set_text_preview("");
  out->set_text_length(0);
  out->set_already_exists(false);
  out->set_existing_task_id("");
  out->set_existing_scene_count(0);
  out->set_file_hash(file_hash);
  out->set_file_size(file_size);

  std::error_code remove_ec;
  fs::remove_all(dir, remove_ec);
  LOG_INFO("UploadDocument stored object bucket=" << bucket << " key=" << key << " bytes=" << written);
  return Status::OK;
}
