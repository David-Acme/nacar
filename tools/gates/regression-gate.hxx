#pragma once

#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <set>
#include <string>
#include <string_view>

namespace nacar::gates
{
Result<bool> runInstructionsGate(const std::filesystem::path& head,
                                 const std::filesystem::path& base);
Result<bool> runWallClockGate(const std::filesystem::path& head,
                              const std::filesystem::path& base);
Result<std::set<std::string>>
benchmarkTargets(const std::filesystem::path& root, std::string_view kind);
}
