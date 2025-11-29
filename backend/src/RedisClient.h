#pragma once
#include <sw/redis++/redis++.h>

namespace redis_client {

void              init();
sw::redis::Redis& instance();

}  // namespace redis_client
