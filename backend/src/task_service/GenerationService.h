#pragma once

#include <grpcpp/grpcpp.h>
#include <wink/v1/task.grpc.pb.h>

namespace task_service::generation {

::grpc::Status ParseDocument(::grpc::ServerContext*, const wink::v1::ParseRequest* in,
                             wink::v1::ParseReply* out);
::grpc::Status RequestGeneration(::grpc::ServerContext*, const wink::v1::RequestGenerationRequest* in,
                                 wink::v1::Generation* out);
::grpc::Status GetGenerations(::grpc::ServerContext*, const wink::v1::GetGenerationsRequest* in,
                              wink::v1::GetGenerationsReply* out);
::grpc::Status GenerateStoryboard(::grpc::ServerContext*, const wink::v1::GenerateStoryboardRequest* in,
                                  wink::v1::GenerateStoryboardReply* out);

}  // namespace task_service::generation
