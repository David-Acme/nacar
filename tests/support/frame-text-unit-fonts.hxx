#pragma once

#include "frameTextFonts.hxx"

#include <cstddef>
#include <span>
#include <string_view>

namespace nacar::test
{
inline std::span<const std::byte> frameTextFontBytes(std::string_view name)
{
  for (const auto& file : frameTextFonts()) {
    if (file.name == name) {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}
}
