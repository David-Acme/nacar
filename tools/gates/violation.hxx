#pragma once

#include <cstddef>
#include <string>

namespace nacar::gates
{
struct Violation
{
  std::string path;
  std::size_t line = 0;
  std::string message;

  friend bool operator==(const Violation&, const Violation&) = default;
};
}
