#pragma once

#include <charconv>
#include <cmath>
#include <concepts>
#include <optional>
#include <string_view>
#include <system_error>

namespace nacar
{
template <typename T>
  requires((std::integral<T> && !std::same_as<T, bool>) ||
           std::floating_point<T>)
std::optional<T> toNumber(std::string_view text)
{
  auto value = T{};
  const auto result =
      std::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
    return std::nullopt;
  }
  if constexpr (std::floating_point<T>) {
    if (!std::isfinite(value)) {
      return std::nullopt;
    }
  }
  return value;
}
}
