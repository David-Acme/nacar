#pragma once

#include "gates/violation.hxx"

#include <string_view>
#include <vector>

namespace nacar::gates
{
std::vector<Violation> checkLogContent(std::string_view path,
                                       std::string_view text);
}
