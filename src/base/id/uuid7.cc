#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/id/id-errors.hxx>
#include <nacar/base/id/uuid7.hxx>
#include <nacar/base/time/instant.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace nacar
{
namespace
{
constexpr std::size_t TEXT_LENGTH = 36;
constexpr std::size_t TIMESTAMP_BYTES = 6;
constexpr std::size_t BITS_PER_BYTE = 8;
constexpr std::size_t VERSION_BYTE = 6;
constexpr std::size_t VARIANT_BYTE = 8;
constexpr unsigned HIGH_NIBBLE_SHIFT = 4;
constexpr unsigned VARIANT_SHIFT = 6;
constexpr std::uint8_t VERSION_7 = 7;
constexpr std::uint8_t RFC_VARIANT = 0b10;
constexpr unsigned HEX_LETTER_BASE = 10;
constexpr std::string_view HEX_DIGITS = "0123456789abcdef";

bool isHyphenPosition(std::size_t position)
{
  return position == 8 || position == 13 || position == 18 || position == 23;
}

std::optional<unsigned> hexValue(char character)
{
  if (character >= '0' && character <= '9') {
    return static_cast<unsigned>(character - '0');
  }
  if (character >= 'a' && character <= 'f') {
    return static_cast<unsigned>(character - 'a') + HEX_LETTER_BASE;
  }
  if (character >= 'A' && character <= 'F') {
    return static_cast<unsigned>(character - 'A') + HEX_LETTER_BASE;
  }
  return std::nullopt;
}

std::optional<Uuid7::Bytes> decodeText(std::string_view text)
{
  if (text.size() != TEXT_LENGTH) {
    return std::nullopt;
  }
  auto octets = Uuid7::Bytes{};
  auto target = octets.begin();
  auto highNibble = std::optional<unsigned>{};
  for (auto position = std::size_t{0}; position < TEXT_LENGTH; ++position) {
    if (isHyphenPosition(position)) {
      if (text[position] != '-') {
        return std::nullopt;
      }
      continue;
    }
    const auto value = hexValue(text[position]);
    if (!value) {
      return std::nullopt;
    }
    if (highNibble) {
      *target = static_cast<std::uint8_t>((*highNibble << HIGH_NIBBLE_SHIFT) |
                                          *value);
      ++target;
      highNibble.reset();
    }
    else {
      highNibble = value;
    }
  }
  return octets;
}
}

Result<Uuid7> Uuid7::parse(std::string_view text)
{
  const auto octets = decodeText(text);
  if (!octets) {
    return fail(id_errors::INVALID_UUID);
  }
  return fromBytes(*octets);
}

Result<Uuid7> Uuid7::fromBytes(const Bytes& octets)
{
  if ((octets[VERSION_BYTE] >> HIGH_NIBBLE_SHIFT) != VERSION_7) {
    return fail(id_errors::NOT_VERSION_7);
  }
  if ((octets[VARIANT_BYTE] >> VARIANT_SHIFT) != RFC_VARIANT) {
    return fail(id_errors::INVALID_UUID);
  }
  return Uuid7{octets};
}

std::string Uuid7::toString() const
{
  auto text = std::string{};
  text.reserve(TEXT_LENGTH);
  for (const auto octet : bytes_) {
    if (isHyphenPosition(text.size())) {
      text.push_back('-');
    }
    text.push_back(
        HEX_DIGITS[static_cast<std::size_t>(octet >> HIGH_NIBBLE_SHIFT)]);
    text.push_back(HEX_DIGITS[static_cast<std::size_t>(octet & 0x0FU)]);
  }
  return text;
}

Instant Uuid7::timestamp() const
{
  auto value = std::uint64_t{0};
  for (const auto octet : std::span{bytes_}.first<TIMESTAMP_BYTES>()) {
    value = (value << BITS_PER_BYTE) | static_cast<std::uint64_t>(octet);
  }
  return instantFromEpochMs(static_cast<std::int64_t>(value));
}

const Uuid7::Bytes& Uuid7::bytes() const
{
  return bytes_;
}

Uuid7::Uuid7(const Bytes& octets) : bytes_{octets} {}
}
