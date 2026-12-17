#pragma once

#include <filesystem>
#include <string>

namespace nacar::test_support
{
class Junction
{
public:
  Junction(const std::filesystem::path& link,
           const std::filesystem::path& target);
  ~Junction();
  Junction(const Junction&) = delete;
  Junction& operator=(const Junction&) = delete;
  Junction(Junction&&) = delete;
  Junction& operator=(Junction&&) = delete;

  const std::string& error() const;

private:
  std::filesystem::path link_;
  std::string error_;
};
}
