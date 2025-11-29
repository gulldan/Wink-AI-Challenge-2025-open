#include "HttpClient.h"

#include <sstream>
#include <stdexcept>

#include "../Logger.h"

namespace utils {

HttpClient::HttpClient(Config cfg) : cfg_(std::move(cfg)) {
  EnsureCurlInitialized();
}

HttpClient::~HttpClient() = default;

void HttpClient::EnsureCurlInitialized() {
  static std::once_flag once;
  std::call_once(once, []() {
    auto rc = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (rc != CURLE_OK) {
      throw std::runtime_error(std::string("curl_global_init failed: ") + curl_easy_strerror(rc));
    }
  });
}

std::string HttpClient::JoinPath(const std::string& base, const std::string& path) {
  if (base.empty())
    return path;
  if (path.empty())
    return base;
  if (base.back() == '/' && path.front() == '/') {
    return base + path.substr(1);
  }
  if (base.back() != '/' && path.front() != '/') {
    return base + "/" + path;
  }
  return base + path;
}

size_t HttpClient::WriteCallback(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* buffer = static_cast<std::string*>(userdata);
  buffer->append(ptr, size * nmemb);
  return size * nmemb;
}

HttpClient::Response HttpClient::Execute(const Request& request) const {
  Response response;

  CURL* raw = curl_easy_init();
  if (!raw) {
    response.errorMessage = "failed to initialize curl";
    return response;
  }
  std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl(raw, &curl_easy_cleanup);

  const std::string url = JoinPath(cfg_.baseUrl, request.path);

  // Setup headers
  curl_slist* headers = nullptr;
  headers             = curl_slist_append(headers, ("Content-Type: " + request.contentType).c_str());
  if (!cfg_.apiKey.empty()) {
    headers = curl_slist_append(headers, ("Authorization: Bearer " + cfg_.apiKey).c_str());
  }
  for (const auto& [key, value] : request.headers) {
    headers = curl_slist_append(headers, (key + ": " + value).c_str());
  }
  std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headerGuard(headers, &curl_slist_free_all);

  // Setup curl options
  curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, WriteCallback);
  curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response.body);
  curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT, cfg_.timeoutSeconds > 0 ? cfg_.timeoutSeconds : 60L);
  curl_easy_setopt(curl.get(), CURLOPT_USERAGENT, cfg_.userAgent.c_str());
  curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);

  // Set method and body
  if (request.method == "POST") {
    curl_easy_setopt(curl.get(), CURLOPT_POST, 1L);
    if (!request.body.empty()) {
      curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, request.body.c_str());
      curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(request.body.size()));
    }
  } else if (request.method == "GET") {
    curl_easy_setopt(curl.get(), CURLOPT_HTTPGET, 1L);
  } else {
    curl_easy_setopt(curl.get(), CURLOPT_CUSTOMREQUEST, request.method.c_str());
    if (!request.body.empty()) {
      curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, request.body.c_str());
      curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE, static_cast<long>(request.body.size()));
    }
  }

  // Execute request
  CURLcode res      = curl_easy_perform(curl.get());
  long     httpCode = 0;
  curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &httpCode);

  if (res != CURLE_OK) {
    response.errorMessage = std::string("HTTP request failed: ") + curl_easy_strerror(res);
    return response;
  }

  response.statusCode = static_cast<int>(httpCode);
  response.success    = (httpCode >= 200 && httpCode < 300);

  if (!response.success) {
    std::ostringstream msg;
    msg << "HTTP " << httpCode;
    if (!response.body.empty()) {
      msg << ": " << response.body.substr(0, 256);
    }
    response.errorMessage = msg.str();
  }

  return response;
}

HttpClient::Response HttpClient::Get(const std::string& path) const {
  Request req;
  req.method = "GET";
  req.path   = path;
  return Execute(req);
}

HttpClient::Response HttpClient::Post(const std::string& path, const std::string& body,
                                      const std::string& contentType) const {
  Request req;
  req.method      = "POST";
  req.path        = path;
  req.body        = body;
  req.contentType = contentType;
  return Execute(req);
}

bool HttpClient::IsHealthy() const {
  auto response = Get("/health");
  return response.success && response.statusCode == 200;
}

}  // namespace utils
