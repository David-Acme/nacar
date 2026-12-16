#pragma once

#include "gates/violation.hxx"

#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace nacar::gates
{
struct IncludeFile
{
  std::string path;
  std::string text;
};

std::vector<Violation> checkIncludes(const std::vector<IncludeFile>& files);
Result<std::vector<Violation>>
checkIncludesTree(const std::filesystem::path& root);
}
