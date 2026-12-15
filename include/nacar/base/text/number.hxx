#pragma once

#include <charconv>
#include <concepts>
#include <optional>
#include <string_view>
#include <system_error>

namespace nacar
{
template <typename T>
  requires(std::integral<T> && !std::same_as<T, bool>)
std::optional<T> toNumber(std::string_view text)
{
  auto value = T{};
  const auto result =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
    return std::nullopt;
  }
  return value;
}

template <typename T>
  requires(std::same_as<T, float> || std::same_as<T, double>)
std::optional<T> toNumber(std::string_view text);
}
