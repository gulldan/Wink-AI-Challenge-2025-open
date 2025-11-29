#pragma once
#include <optional>
#include <string>

struct ParseJobPayload;

namespace parser_workflow {

bool Process(const ParseJobPayload& payload);

}
