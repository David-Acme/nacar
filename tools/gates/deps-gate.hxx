#pragma once

#include "gates/violation.hxx"

#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace nacar::gates
{
struct DependencyFile
{
  std::string path;
  std::string text;
};

std::vector<Violation>
checkDependencies(const std::vector<DependencyFile>& files);
Result<std::vector<Violation>> checkDeps(const std::filesystem::path& root);
}
