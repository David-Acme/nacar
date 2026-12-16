#pragma once

#include <filesystem>
#include <nacar/base/error/result.hxx>

namespace nacar::gates
{
Result<bool> runInstructionsGate(const std::filesystem::path& head,
                                 const std::filesystem::path& base);
Result<bool> runWallClockGate(const std::filesystem::path& head,
                              const std::filesystem::path& base);
}
