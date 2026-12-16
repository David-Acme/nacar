#pragma once

#include "gates/violation.hxx"

#include <cstddef>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::gates
{
struct Signature
{
  std::size_t line = 0;
  std::string text;

  friend bool operator==(const Signature&, const Signature&) = default;
};

Result<std::vector<Signature>> abiSignatures(std::string_view headerText);
std::vector<Violation> checkAbi(std::string_view headerText,
                                std::string_view listText);
Result<std::vector<Violation>> checkAbiTree(const std::filesystem::path& root);
}
