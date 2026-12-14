#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/clock.hxx>
#include <nacar/base/time/instant.hxx>
#include <string>
#include <string_view>

namespace nacar
{
class Uuid7
{
public:
  using Bytes = std::array<std::uint8_t, 16>;

  static Uuid7 generate(const Clock& clock);
  static Result<Uuid7> parse(std::string_view text);
  static Result<Uuid7> fromBytes(const Bytes& octets);

  std::string toString() const;
  Instant timestamp() const;
  const Bytes& bytes() const;

  friend auto operator<=>(const Uuid7&, const Uuid7&) = default;

private:
  explicit Uuid7(const Bytes& octets);

  Bytes bytes_;
};
}

namespace std
{
template <>
struct hash<nacar::Uuid7>
{
  std::size_t operator()(const nacar::Uuid7& id) const noexcept
  {
    auto value = std::size_t{0};
    for (const auto octet : id.bytes()) {
      value = (value * 31U) ^ static_cast<std::size_t>(octet);
    }
    return value;
  }
};
}
