#pragma once

#include <filesystem>
#include <nacar/base/error/result.hxx>

namespace nacar::gates
{
Result<bool> runSizeGate(const std::filesystem::path& root);
}
