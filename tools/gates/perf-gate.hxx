#pragma once

#include <filesystem>
#include <nacar/base/error/result.hxx>

namespace nacar::gates
{
Result<bool> runPerfGate(const std::filesystem::path& root);
}
