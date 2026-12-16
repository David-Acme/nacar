#pragma once

#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace nacar::gates
{
struct ProcessRequest
{
  std::filesystem::path program;
  std::vector<std::string> arguments;
  std::vector<std::string> environment;
};

struct ProcessResult
{
  int exitCode = 0;
  std::string output;
};

bool measurementSupported();
std::vector<std::string> measurementEnvironment();
Result<ProcessResult> runProcess(const ProcessRequest& request);
}
