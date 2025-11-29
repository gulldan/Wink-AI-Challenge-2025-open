#pragma once

#include <curl/curl.h>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace utils {

// HTTP client wrapper around libcurl (DRY - eliminates duplicate HTTP code)
// Thread-safe, handles initialization, retries, and common HTTP operations
class HttpClient {
 public:
  struct Config {
    std::string baseUrl;
    long        timeoutSeconds = 60;
    std::string userAgent      = "wink-http-client/1.0";
    std::string apiKey;  // Optional API key for Authorization header
  };

  struct Request {
    std::string                                      method = "GET";
    std::string                                      path;
    std::string                                      body;
    std::string                                      contentType = "application/json";
    std::vector<std::pair<std::string, std::string>> headers;
  };

  struct Response {
    int         statusCode = 0;
    std::string body;
    bool        success = false;
    std::string errorMessage;
  };

  explicit HttpClient(Config cfg);
  ~HttpClient();

  // Perform HTTP request
  Response Execute(const Request& request) const;

  // Convenience methods
  Response Get(const std::string& path) const;
  Response Post(const std::string& path, const std::string& body,
                const std::string& contentType = "application/json") const;

  // Health check
  bool IsHealthy() const;

 private:
  Config             cfg_;
  mutable std::mutex mutex_;  // For thread-safe curl_global_init

  static void        EnsureCurlInitialized();
  static std::string JoinPath(const std::string& base, const std::string& path);
  static size_t      WriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata);
};

}  // namespace utils
