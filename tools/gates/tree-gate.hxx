#pragma once

#include "gates/violation.hxx"

#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::gates
{
bool isKnownGate(std::string_view gate);
Result<std::vector<Violation>> checkTree(std::string_view gate,
                                         const std::filesystem::path& root);
}
