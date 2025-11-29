#include "MinioS3.h"

#include <aws/core/Aws.h>
#include <aws/core/Region.h>
#include <aws/core/auth/AWSCredentials.h>
#include <aws/core/auth/AWSCredentialsProvider.h>
#include <aws/core/auth/signer/AWSAuthV4Signer.h>
#include <aws/core/client/ClientConfiguration.h>
#include <aws/core/http/HttpTypes.h>
#include <aws/s3/S3Client.h>
#include <aws/s3/model/CreateBucketRequest.h>
#include <aws/s3/model/DeleteObjectRequest.h>
#include <aws/s3/model/GetObjectRequest.h>
#include <aws/s3/model/HeadBucketRequest.h>
#include <aws/s3/model/HeadObjectRequest.h>
#include <aws/s3/model/PutObjectRequest.h>
#include <fstream>

#include "../src/AwsRuntime.h"

namespace {
std::string ensureLeadingSlash(std::string value) {
  if (!value.empty() && value.front() != '/')
    value.insert(value.begin(), '/');
  return value;
}
}  // namespace

MinioS3Adapter::MinioS3Adapter(const std::string& endpoint, const std::string& publicEndpoint,
                               const std::string& accessKey, const std::string& secretKey, bool useSsl) {
  aws_runtime::ensure();
  auto normalizedEndpoint = endpoint;
  if (normalizedEndpoint.size() > 1 && normalizedEndpoint.back() == '/')
    normalizedEndpoint.pop_back();
  Aws::Client::ClientConfiguration cfg;
  cfg.endpointOverride = normalizedEndpoint;
  cfg.scheme           = useSsl ? Aws::Http::Scheme::HTTPS : Aws::Http::Scheme::HTTP;
  cfg.region           = Aws::Region::US_EAST_1;
  cfg.verifySSL        = useSsl;

  Aws::Auth::AWSCredentials creds(accessKey.c_str(), secretKey.c_str());
  client_ = std::make_unique<Aws::S3::S3Client>(
      creds, cfg, Aws::Client::AWSAuthV4Signer::PayloadSigningPolicy::Never, false);
  endpoint_       = normalizedEndpoint;
  publicEndpoint_ = publicEndpoint.empty() ? endpoint_ : publicEndpoint;
  if (publicEndpoint_.size() > 1 && publicEndpoint_.back() == '/')
    publicEndpoint_.pop_back();
}

MinioS3Adapter::~MinioS3Adapter() = default;

bool MinioS3Adapter::ensureBucket(const std::string& bucketName) const {
  Aws::S3::Model::HeadBucketRequest head;
  head.WithBucket(bucketName.c_str());
  auto headOut = client_->HeadBucket(head);
  if (headOut.IsSuccess())
    return true;

  Aws::S3::Model::CreateBucketRequest req;
  req.WithBucket(bucketName.c_str());
  auto outcome = client_->CreateBucket(req);
  return outcome.IsSuccess();
}

bool MinioS3Adapter::putObject(const std::string& bucketName, const Aws::String& key,
                               const Aws::String& uploadFilePath, const std::string& contentType) const {
  Aws::S3::Model::PutObjectRequest req;
  req.WithBucket(bucketName.c_str()).WithKey(key);
  auto input_data = Aws::MakeShared<Aws::FStream>("PutObjectInputStream", uploadFilePath.c_str(),
                                                  std::ios_base::in | std::ios_base::binary);
  req.SetBody(input_data);
  req.SetContentType(contentType.c_str());
  auto outcome = client_->PutObject(req);
  return outcome.IsSuccess();
}

bool MinioS3Adapter::getObject(const std::string& bucketName, const std::string& key,
                               const Aws::String& saveFilePath) const {
  Aws::S3::Model::GetObjectRequest req;
  req.WithBucket(bucketName.c_str()).WithKey(key.c_str());
  auto outcome = client_->GetObject(req);
  if (!outcome.IsSuccess())
    return false;
  auto&         s = outcome.GetResultWithOwnership().GetBody();
  std::ofstream out(saveFilePath.c_str(), std::ios::binary);
  out << s.rdbuf();
  return true;
}

bool MinioS3Adapter::objectExists(const std::string& bucketName, const std::string& key) const {
  Aws::S3::Model::HeadObjectRequest req;
  req.WithBucket(bucketName.c_str()).WithKey(key.c_str());
  auto outcome = client_->HeadObject(req);
  return outcome.IsSuccess();
}

bool MinioS3Adapter::deleteObject(const std::string& bucketName, const Aws::String& key) const {
  Aws::S3::Model::DeleteObjectRequest req;
  req.WithBucket(bucketName.c_str()).WithKey(key);
  auto outcome = client_->DeleteObject(req);
  return outcome.IsSuccess();
}

std::string MinioS3Adapter::rewriteToPublicEndpoint(const std::string& url) const {
  if (publicEndpoint_.empty() || publicEndpoint_ == endpoint_)
    return url;

  auto        schemePos = url.find("://");
  auto        pathPos   = url.find('/', schemePos == std::string::npos ? 0 : schemePos + 3);
  std::string path;
  if (pathPos != std::string::npos)
    path = url.substr(pathPos);
  else
    path = std::string();
  path = ensureLeadingSlash(path);
  return publicEndpoint_ + path;
}

std::string MinioS3Adapter::buildObjectUrl(const std::string& bucket, const std::string& key) const {
  std::string path = "/" + bucket + "/" + key;
  return publicEndpoint_ + path;
}

std::string MinioS3Adapter::presignPutUrl(const std::string& bucket, const std::string& key,
                                          unsigned expiresSeconds) const {
  auto url = client_->GeneratePresignedUrl(bucket.c_str(), key.c_str(), Aws::Http::HttpMethod::HTTP_PUT,
                                           expiresSeconds);
  return rewriteToPublicEndpoint(url);
}

std::string MinioS3Adapter::presignGetUrl(const std::string& bucket, const std::string& key,
                                          unsigned expiresSeconds) const {
  auto url = client_->GeneratePresignedUrl(bucket.c_str(), key.c_str(), Aws::Http::HttpMethod::HTTP_GET,
                                           expiresSeconds);
  return rewriteToPublicEndpoint(url);
}
