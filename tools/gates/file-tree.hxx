#pragma once

#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace nacar::gates
{
Result<std::vector<std::string>> listFiles(const std::filesystem::path& root);
Result<std::string> readFile(const std::filesystem::path& file);
}
