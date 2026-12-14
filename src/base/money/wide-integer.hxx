#pragma once

#include <cstdint>

namespace nacar::wide
{
struct Unsigned128
{
  std::uint64_t high = 0;
  std::uint64_t low = 0;

  friend bool operator==(const Unsigned128&, const Unsigned128&) = default;
};

struct Division
{
  Unsigned128 quotient;
  std::uint64_t remainder = 0;
};

Unsigned128 multiply(std::uint64_t left, std::uint64_t right);
Division divide(Unsigned128 dividend, std::uint64_t divisor);
}
