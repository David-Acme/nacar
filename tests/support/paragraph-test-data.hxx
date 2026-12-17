#pragma once

#include "paragraphTestFiles.hxx"

#include <cstddef>
#include <span>
#include <string>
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

inline std::string paragraphCorpusText(std::string_view name)
{
  for (const auto& file : paragraphTestFiles()) {
    if (file.name == name) {
      auto text = std::string{};
      for (const auto byte : file.bytes) {
        text.push_back(static_cast<char>(byte));
      }
      if (text.ends_with('\n')) {
        text.pop_back();
      }
      return text;
    }
  }
  return {};
}
}
