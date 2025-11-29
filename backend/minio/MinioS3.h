#ifndef MINIOS3_H
#define MINIOS3_H

#include <aws/core/utils/memory/stl/AWSString.h>  // for String
#include <memory>
#include <string>

namespace Aws {
namespace S3 {
class S3Client;
}
}  // namespace Aws

class MinioS3Adapter {
 private:
  std::unique_ptr<Aws::S3::S3Client> client_;
  std::string                        endpoint_;
  std::string                        publicEndpoint_;

  std::string rewriteToPublicEndpoint(const std::string& url) const;

 public:
  MinioS3Adapter(const std::string& endpoint, const std::string& publicEndpoint, const std::string& accessKey,
                 const std::string& secretKey, bool useSsl);
  ~MinioS3Adapter();

  bool ensureBucket(const std::string& bucketName) const;
  bool putObject(const std::string& bucketName, const Aws::String& key, const Aws::String& uploadFilePath,
                 const std::string& contentType) const;
  bool getObject(const std::string& bucketName, const std::string& key,
                 const Aws::String& saveFilePath) const;
  bool objectExists(const std::string& bucketName, const std::string& key) const;
  bool deleteObject(const std::string& bucketName, const Aws::String& key) const;

  std::string buildObjectUrl(const std::string& bucket, const std::string& key) const;
  std::string presignPutUrl(const std::string& bucket, const std::string& key,
                            unsigned expiresSeconds = 3600) const;
  std::string presignGetUrl(const std::string& bucket, const std::string& key,
                            unsigned expiresSeconds = 3600) const;

  const std::string& publicEndpoint() const {
    return publicEndpoint_;
  }

  Aws::S3::S3Client* raw() const {
    return client_.get();
  }
};
#endif
