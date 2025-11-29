#pragma once

#include <aws/core/Aws.h>

namespace aws_runtime {

namespace detail {
struct RuntimeHolder {
  RuntimeHolder() {
    Aws::InitAPI(options);
  }
  ~RuntimeHolder() {
    Aws::ShutdownAPI(options);
  }
  Aws::SDKOptions options;
};
}  // namespace detail

inline void ensure() {
  static detail::RuntimeHolder holder;
  (void)holder;
}

}  // namespace aws_runtime
