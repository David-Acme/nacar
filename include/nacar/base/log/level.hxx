#pragma once

#include <cstdint>

namespace nacar::log
{
enum class Level : std::uint8_t
{
  trace,
  debug,
  info,
  warn,
  error
};
}
