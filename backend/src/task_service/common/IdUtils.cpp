#include "IdUtils.h"

#include <aws/core/utils/UUID.h>

#include "../../AwsRuntime.h"

namespace task_service {

std::string new_id() {
  aws_runtime::ensure();
  return std::string(Aws::Utils::UUID::RandomUUID());
}

}  // namespace task_service
