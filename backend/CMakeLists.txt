cmake_minimum_required(VERSION 3.20)
project(wink_backend LANGUAGES CXX)

# Add cmake modules directory for custom find modules (e.g., Findhiredis)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

# Generate compile_commands.json for clang-tidy, IWYU, and other tools
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Try CONFIG mode first (for Arch Linux with protobuf 33.0+)
# This ensures all targets including libupb are loaded before gRPC
# In Debian, protobuf doesn't provide CONFIG files, so gRPC will handle it
find_package(Protobuf CONFIG QUIET)
# Only use MODULE mode if CONFIG wasn't found AND we need protoc before gRPC loads
# Actually, let gRPC handle protobuf loading in Debian to avoid conflicts
if(NOT Protobuf_FOUND)
  # In Debian, gRPC will load protobuf via MODULE mode through its dependencies
  # We still need to find protobuf for protoc executable
  find_package(Protobuf REQUIRED MODULE)
endif()

find_package(gRPC CONFIG REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBPQXX REQUIRED libpqxx)

find_package(AWSSDK REQUIRED COMPONENTS s3 core)
find_package(absl CONFIG REQUIRED)
find_package(CURL REQUIRED)
find_package(Iconv REQUIRED)
find_package(redis++ REQUIRED)

set(PROTO_ROOT ${CMAKE_SOURCE_DIR}/grpc)
set(PROTO_FILES
  ${PROTO_ROOT}/wink/v1/upload.proto
  ${PROTO_ROOT}/wink/v1/task.proto
)

set(GENERATED_DIR ${CMAKE_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${GENERATED_DIR})

get_target_property(Protobuf_PROTOC_EXECUTABLE protobuf::protoc LOCATION)
if(NOT Protobuf_PROTOC_EXECUTABLE)
  message(FATAL_ERROR "protoc not found")
endif()
find_program(GRPC_CPP_PLUGIN_EXECUTABLE NAMES grpc_cpp_plugin REQUIRED)

set(GENERATED_SRCS "")
set(GENERATED_HDRS "")

foreach(proto ${PROTO_FILES})
  file(RELATIVE_PATH rel ${PROTO_ROOT} ${proto})
  string(REGEX REPLACE "\\.proto$" "" rel_base "${rel}")

  set(pb_cc   ${GENERATED_DIR}/${rel_base}.pb.cc)
  set(pb_h    ${GENERATED_DIR}/${rel_base}.pb.h)
  set(grpc_cc ${GENERATED_DIR}/${rel_base}.grpc.pb.cc)
  set(grpc_h  ${GENERATED_DIR}/${rel_base}.grpc.pb.h)

  get_filename_component(out_dir ${pb_cc} DIRECTORY)
  add_custom_command(
    OUTPUT ${pb_cc} ${pb_h}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${out_dir}
    COMMAND ${Protobuf_PROTOC_EXECUTABLE}
            -I ${PROTO_ROOT}
            --cpp_out=${GENERATED_DIR}
            ${proto}
    DEPENDS ${proto}
    COMMENT "protoc C++ for ${rel}"
    VERBATIM
  )

  add_custom_command(
    OUTPUT ${grpc_cc} ${grpc_h}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${out_dir}
    COMMAND ${Protobuf_PROTOC_EXECUTABLE}
            -I ${PROTO_ROOT}
            --grpc_out=${GENERATED_DIR}
            --plugin=protoc-gen-grpc=${GRPC_CPP_PLUGIN_EXECUTABLE}
            ${proto}
    DEPENDS ${proto}
    COMMENT "protoc gRPC for ${rel}"
    VERBATIM
  )

  list(APPEND GENERATED_SRCS ${pb_cc} ${grpc_cc})
  list(APPEND GENERATED_HDRS ${pb_h}  ${grpc_h})
endforeach()

add_library(proto_lib ${GENERATED_SRCS} ${GENERATED_HDRS})
target_include_directories(proto_lib PUBLIC ${GENERATED_DIR} ${PROTO_ROOT})
target_link_libraries(proto_lib PUBLIC protobuf::libprotobuf gRPC::grpc++)

add_executable(wink_backend
  src/main_grpc.cpp
  src/AppConfig.cpp
  src/Db.cpp
  src/Metrics.cpp
  src/RedisClient.cpp
  src/ParseJobQueue.cpp
  src/ImageJobQueue.cpp
  src/ExportJobQueue.cpp
  src/ParserWorker.cpp
  src/ParserWorkflow.cpp
  minio/MinioS3.cpp
  grpc/UploadServiceImpl.cpp
  grpc/TaskServiceImpl.cpp
  src/parser/ParserService.cpp
  src/StoryboardService.cpp
  src/EntityExtractionService.cpp
  src/MLServiceClient.cpp
  src/utils/HttpClient.cpp
  src/task_service/ExportService.cpp
  src/task_service/generation/GenerationServiceParse.cpp
  src/task_service/generation/GenerationServiceRequest.cpp
  src/task_service/generation/GenerationServiceGet.cpp
  src/task_service/generation/GenerationServiceStoryboard.cpp
  src/task_service/frame_jobs/FrameJobServiceEdit.cpp
  src/task_service/frame_jobs/FrameJobServiceAnimate.cpp
  src/task_service/frame_jobs/FrameJobServiceQuery.cpp
  src/task_service/FrameService.cpp
  src/task_service/SceneService.cpp
  src/task_service/TaskService.cpp
  src/task_service/JobService.cpp
  src/task_service/NotificationService.cpp
  src/task_service/common/ProtoUtils.cpp
  src/task_service/common/ExportUtils.cpp
  src/task_service/common/export/ExportUtilsPlaceholders.cpp
  src/task_service/common/NotificationUtils.cpp
  src/task_service/common/StoryboardUtils.cpp
  src/task_service/common/IdUtils.cpp
)

target_include_directories(wink_backend PRIVATE src minio grpc include ${GENERATED_DIR})
target_link_libraries(wink_backend
  PRIVATE proto_lib
          ${LIBPQXX_LIBRARIES}
          gRPC::grpc++ gRPC::grpc gRPC::grpc++_reflection
          aws-cpp-sdk-s3 aws-cpp-sdk-core
          absl::strings absl::status absl::time absl::base CURL::libcurl
          Iconv::Iconv
          redis++::redis++
)

set_target_properties(wink_backend PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}
)
foreach(cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
  string(TOUPPER ${cfg} CFG_UPPER)
  set_target_properties(wink_backend PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY_${CFG_UPPER} ${CMAKE_BINARY_DIR}
  )
endforeach()
