#pragma once

#include <string_view>
#include <vector>
#include "violation.hxx"

namespace nacar::gates
{
std::vector<Violation> checkBanned(std::string_view path,
                                   std::string_view text);
}
