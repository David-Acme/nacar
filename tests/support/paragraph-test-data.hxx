#pragma once

#include "paragraphTestFiles.hxx"

#include <cstddef>
#include <span>
#include <string_view>

namespace nacar::test
{
inline std::span<const std::byte> paragraphTestFontBytes()
{
  for (const auto& file : paragraphTestFiles()) {
    if (file.name == "nacar-test-bidi.ttf") {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}

inline std::string_view paragraphCorpusText(std::string_view name)
{
  for (const auto& file : paragraphTestFiles()) {
    if (file.name == name) {
      auto text =
          std::string_view{reinterpret_cast<const char*>(file.bytes.data()),
                           file.bytes.size()};
      if (text.ends_with('\n')) {
        text.remove_suffix(1);
      }
      return text;
    }
  }
  return {};
}
}
