#include <cmath>
#include <concepts>
#include <fast_float/fast_float.h>
#include <nacar/base/text/number.hxx>
#include <optional>
#include <string_view>
#include <system_error>

namespace nacar
{
template <typename T>
  requires(std::same_as<T, float> || std::same_as<T, double>)
std::optional<T> toNumber(std::string_view text)
{
  auto value = T{};
  const auto result =
      fast_float::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
    return std::nullopt;
  }
  if (!std::isfinite(value)) {
    return std::nullopt;
  }
  return value;
}

template std::optional<float> toNumber<float>(std::string_view text);
template std::optional<double> toNumber<double>(std::string_view text);
}
