#pragma once
#include <grpcpp/grpcpp.h>
#include <mutex>
#include <string>
#include <unordered_map>
#include <wink/v1/upload.grpc.pb.h>

struct UploadSession {
  std::string upload_id;
  std::string filename;           // sanitized name used for storage
  std::string original_filename;  // as provided by the client
  std::string content_type;
  std::string tmp_path;
  std::string meta_dir;
  uint64_t    size_bytes = 0, written = 0;
};

class UploadServiceImpl final : public wink::v1::UploadService::Service {
 public:
  UploadServiceImpl();

  ::grpc::Status Health(::grpc::ServerContext*, const wink::v1::HealthRequest*,
                        wink::v1::HealthReply*) override;

  ::grpc::Status StartUpload(::grpc::ServerContext*, const wink::v1::StartUploadRequest*,
                             wink::v1::StartUploadReply*) override;
  ::grpc::Status UploadChunk(::grpc::ServerContext*, const wink::v1::UploadChunkRequest*,
                             wink::v1::UploadChunkReply*) override;
  ::grpc::Status FinishUpload(::grpc::ServerContext*, const wink::v1::FinishUploadRequest*,
                              wink::v1::UploadResult*) override;
  ::grpc::Status AbortUpload(::grpc::ServerContext*, const wink::v1::AbortUploadRequest*,
                             wink::v1::AbortUploadReply*) override;

  ::grpc::Status UploadDocument(::grpc::ServerContext*, ::grpc::ServerReader<wink::v1::UploadChunkStream>*,
                                wink::v1::UploadResult*) override;

 private:
  std::mutex                                     mu_;
  std::unordered_map<std::string, UploadSession> sessions_;
};
