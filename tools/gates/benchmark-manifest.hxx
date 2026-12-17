#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace nacar::gates
{
struct Series
{
  std::string unit;
  std::vector<double> values;
};

struct Benchmark
{
  std::string name;
  std::filesystem::path path;
  std::vector<std::string> arguments;
  std::map<std::string, Series, std::less<>> metrics;
};

Result<std::vector<Benchmark>> readManifest(const std::filesystem::path& root,
                                            const std::filesystem::path& file);
}
