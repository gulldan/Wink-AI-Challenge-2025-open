#pragma once
#include <optional>
#include <string>

struct ParseOutcome {
  std::string parsed_key;
  long long   text_length = 0;
  std::string text_utf8;
  std::string source_encoding;
  bool        transcoded = false;
};

class ParserService {
 public:
  struct Config {
    std::string s3_endpoint;
    std::string s3_access_key;
    std::string s3_secret_key;
    bool        s3_use_ssl = false;
    std::string tika_url;
    std::string default_bucket = "documents";
  };

  explicit ParserService(const Config& cfg);
  ~ParserService();

  ParseOutcome ParseAndStore(const std::string& bucket, const std::string& key,
                             const std::optional<std::string>& content_type);

 private:
  struct Impl;
  Impl* impl_;
};
