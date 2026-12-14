#pragma once

#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>
#include "source-scanner.hxx"
#include "violation.hxx"

namespace nacar::gates
{
std::vector<Comment> cmakeComments(std::string_view text);
std::vector<Violation> checkComments(std::string_view path,
                                     std::string_view text);
}
