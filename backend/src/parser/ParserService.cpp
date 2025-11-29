#include "ParserService.h"

#include <algorithm>
#include <array>
#include <aws/core/Aws.h>
#include <aws/core/auth/AWSCredentials.h>
#include <aws/core/client/ClientConfiguration.h>
#include <aws/s3/S3Client.h>
#include <aws/s3/model/GetObjectRequest.h>
#include <aws/s3/model/PutObjectRequest.h>
#include <cctype>
#include <cstring>
#include <curl/curl.h>
#include <iconv.h>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "../AwsRuntime.h"
#include "../Logger.h"

namespace {
inline std::runtime_error Err(const std::string& msg) {
  return std::runtime_error(msg);
}
static size_t CurlWrite(void* contents, size_t size, size_t nmemb, void* userp) {
  auto* buf = static_cast<std::string*>(userp);
  buf->append(static_cast<char*>(contents), size * nmemb);
  return size * nmemb;
}

static bool isValidUtf8(const std::string& data) {
  const unsigned char* bytes = reinterpret_cast<const unsigned char*>(data.data());
  size_t               len   = data.size();
  size_t               i     = 0;
  while (i < len) {
    unsigned char c = bytes[i];
    if (c <= 0x7F) {
      ++i;
      continue;
    }
    size_t cont = 0;
    if ((c & 0xE0) == 0xC0) {
      cont = 1;
    } else if ((c & 0xF0) == 0xE0) {
      cont = 2;
    } else if ((c & 0xF8) == 0xF0) {
      cont = 3;
    } else {
      return false;
    }
    if (i + cont >= len) {
      return false;
    }
    for (size_t j = 1; j <= cont; ++j) {
      if ((bytes[i + j] & 0xC0) != 0x80) {
        return false;
      }
    }
    i += cont + 1;
  }
  return true;
}

struct NormalizedText {
  std::string value;
  std::string detectedEncoding;
  bool        transcoded = false;
};

static std::string iconvConvert(const std::string& input, const std::string& fromEncoding) {
  iconv_t cd = iconv_open("UTF-8//TRANSLIT", fromEncoding.c_str());
  if (cd == (iconv_t)-1) {
    return {};
  }

  size_t      inBytesLeft  = input.size();
  size_t      outBytesLeft = inBytesLeft * 4 + 32;  // allow expansion
  std::string output;
  output.resize(outBytesLeft);

  const char* inBuf  = input.data();
  char*       outBuf = output.data();

  while (inBytesLeft > 0) {
    size_t res = iconv(cd, const_cast<char**>(&inBuf), &inBytesLeft, &outBuf, &outBytesLeft);
    if (res == static_cast<size_t>(-1)) {
      iconv_close(cd);
      return {};
    }
  }

  size_t res = iconv(cd, nullptr, nullptr, &outBuf, &outBytesLeft);
  if (res == static_cast<size_t>(-1)) {
    iconv_close(cd);
    return {};
  }

  iconv_close(cd);
  output.resize(output.size() - outBytesLeft);
  return output;
}

static NormalizedText normalizeToUtf8(const std::string& text) {
  NormalizedText result{text, "UTF-8", false};
  if (text.empty())
    return result;
  if (isValidUtf8(text))
    return result;

  static const std::array<const char*, 9> encodings = {"UTF-16LE", "UTF-16BE",   "UTF-32LE",
                                                       "UTF-32BE", "CP1251",     "WINDOWS-1251",
                                                       "KOI8-R",   "ISO-8859-5", "MACROMAN"};

  for (const char* enc : encodings) {
    std::string converted = iconvConvert(text, enc);
    if (!converted.empty() && isValidUtf8(converted)) {
      return NormalizedText{std::move(converted), enc, true};
    }
  }

  // As a last resort, try ASCII
  std::string ascii = iconvConvert(text, "ASCII");
  if (!ascii.empty() && isValidUtf8(ascii)) {
    return NormalizedText{std::move(ascii), "ASCII", true};
  }

  result.detectedEncoding = "unknown";
  return result;
}

static std::string trim_copy(const std::string& s) {
  auto itStart = std::find_if_not(s.begin(), s.end(), [](unsigned char ch) { return std::isspace(ch); });
  auto itEnd =
      std::find_if_not(s.rbegin(), s.rend(), [](unsigned char ch) { return std::isspace(ch); }).base();
  if (itStart >= itEnd)
    return {};
  return std::string(itStart, itEnd);
}
}  // namespace

struct ParserService::Impl {
  std::shared_ptr<Aws::S3::S3Client> s3;
  Config                             cfg;

  explicit Impl(const Config& c) : cfg(c) {
    aws_runtime::ensure();
    Aws::Client::ClientConfiguration cc;
    cc.endpointOverride = cfg.s3_endpoint.c_str();
    cc.scheme           = cfg.s3_use_ssl ? Aws::Http::Scheme::HTTPS : Aws::Http::Scheme::HTTP;
    cc.verifySSL        = cfg.s3_use_ssl;
    cc.region           = "us-east-1";
    Aws::Auth::AWSCredentials creds(cfg.s3_access_key.c_str(), cfg.s3_secret_key.c_str());

    Aws::S3::S3ClientConfiguration s3cfg(cc);
    s3cfg.endpointOverride = cc.endpointOverride;
    s3cfg.region           = cc.region;
    s3cfg.scheme           = cc.scheme;
    s3cfg.verifySSL        = cc.verifySSL;

    s3 = std::make_shared<Aws::S3::S3Client>(
        creds, s3cfg, Aws::Client::AWSAuthV4Signer::PayloadSigningPolicy::Never, false);
    LOG_INFO("ParserService initialized endpoint=" << cfg.s3_endpoint << " bucket=" << cfg.default_bucket);
  }

  ~Impl() = default;

  std::string getObjectToString(const std::string& bucket, const std::string& key) {
    Aws::S3::Model::GetObjectRequest req;
    req.SetBucket(bucket.c_str());
    req.SetKey(key.c_str());
    auto outcome = s3->GetObject(req);
    if (!outcome.IsSuccess()) {
      std::ostringstream oss;
      oss << "S3 GetObject failed: " << outcome.GetError().GetMessage();
      throw Err(oss.str());
    }
    LOG_DEBUG("ParserService fetched object bucket=" << bucket << " key=" << key);
    auto&       stream = outcome.GetResult().GetBody();
    std::string bytes((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    return bytes;
  }

  void putStringObject(const std::string& bucket, const std::string& key, const std::string& data,
                       const std::string& contentType) {
    Aws::S3::Model::PutObjectRequest req;
    req.SetBucket(bucket.c_str());
    req.SetKey(key.c_str());
    req.SetContentType(contentType.c_str());
    auto stream = Aws::MakeShared<Aws::StringStream>("PutObjectStream");
    (*stream) << data;
    req.SetBody(stream);
    auto outcome = s3->PutObject(req);
    if (!outcome.IsSuccess()) {
      std::ostringstream oss;
      oss << "S3 PutObject failed: " << outcome.GetError().GetMessage();
      throw Err(oss.str());
    }
    LOG_DEBUG("ParserService stored parsed object bucket=" << bucket << " key=" << key
                                                           << " contentType=" << contentType);
  }

  std::string tikaExtract(const std::string& bytes, const std::optional<std::string>& contentType) {
    CURL* curl = curl_easy_init();
    if (!curl)
      throw Err("curl init failed");
    std::string        url = cfg.tika_url + "/tika";
    std::string        response;
    struct curl_slist* headers = nullptr;
    headers                    = curl_slist_append(headers, "Accept: text/plain");
    if (contentType && !contentType->empty()) {
      std::string ct = "Content-Type: " + *contentType;
      headers        = curl_slist_append(headers, ct.c_str());
    }
    headers = curl_slist_append(headers, "Accept-Charset: UTF-8");
    headers = curl_slist_append(headers, "Connection: keep-alive");
    headers = curl_slist_append(headers, "X-Tika-PDFextractInlineImages: false");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "PUT");
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, bytes.data());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(bytes.size()));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, CurlWrite);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 180L);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "gzip,deflate");
    curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
    curl_easy_setopt(curl, CURLOPT_TCP_KEEPIDLE, 30L);
    curl_easy_setopt(curl, CURLOPT_TCP_KEEPINTVL, 15L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);

    CURLcode res  = curl_easy_perform(curl);
    long     code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &code);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || code != 200) {
      std::ostringstream oss;
      oss << "Tika HTTP error code=" << code << " curl=" << curl_easy_strerror(res);
      throw Err(oss.str());
    }
    LOG_DEBUG("ParserService Tika extracted " << response.size() << " bytes");
    return response;
  }

  ParseOutcome run(const std::string& bucket, const std::string& key,
                   const std::optional<std::string>& contentType) {
    const std::string b          = bucket.empty() ? cfg.default_bucket : bucket;
    const std::string fileBytes  = getObjectToString(b, key);
    const std::string text       = tikaExtract(fileBytes, contentType);
    auto              normalized = normalizeToUtf8(text);
    const std::string parsedKey  = "parsed/" + key + ".txt";
    const std::string payload    = normalized.value.empty() ? text : normalized.value;
    const std::string trimmed    = trim_copy(payload);
    putStringObject(b, parsedKey, trimmed, "text/plain; charset=utf-8");

    LOG_INFO("ParserService parsed document bucket="
             << b << " key=" << key << " parsed_key=" << parsedKey << " bytes=" << trimmed.size()
             << " encoding=" << normalized.detectedEncoding << " transcoded=" << normalized.transcoded);
    ParseOutcome out;
    out.parsed_key      = parsedKey;
    out.text_length     = static_cast<long long>(trimmed.size());
    out.text_utf8       = trimmed;
    out.source_encoding = normalized.detectedEncoding;
    out.transcoded      = normalized.transcoded;
    return out;
  }
};

ParserService::ParserService(const Config& cfg) : impl_(new Impl(cfg)) {}
ParserService::~ParserService() {
  delete impl_;
}

ParseOutcome ParserService::ParseAndStore(const std::string& bucket, const std::string& key,
                                          const std::optional<std::string>& content_type) {
  return impl_->run(bucket, key, content_type);
}
