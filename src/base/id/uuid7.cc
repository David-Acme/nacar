#include "base/id/secure-random.hxx"
#include "base/id/uuid7-counter.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <nacar/base/error/result.hxx>
#include <nacar/base/id/id-errors.hxx>
#include <nacar/base/id/uuid7.hxx>
#include <nacar/base/time/clock.hxx>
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
constexpr std::size_t VERSION_BYTE = 6;
constexpr std::size_t VARIANT_BYTE = 8;
constexpr std::size_t RANDOM_BYTES = 10;
constexpr std::size_t RANDOM_TAIL_BYTES = 7;
constexpr unsigned BITS_PER_BYTE = 8;
constexpr unsigned HIGH_NIBBLE_SHIFT = 4;
constexpr unsigned VARIANT_SHIFT = 6;
constexpr unsigned LOW_BYTE_MASK = 0xFF;
constexpr unsigned VARIANT_RANDOM_MASK = 0x3F;
constexpr unsigned COUNTER_SEED_MASK = 0x7FF;
constexpr std::uint16_t MAX_COUNTER = 0xFFF;
constexpr std::uint64_t MAX_TIMESTAMP = (std::uint64_t{1} << 48U) - 1U;
constexpr std::uint8_t VERSION_7 = 7;
constexpr std::uint8_t RFC_VARIANT = 0b10;
constexpr unsigned HEX_LETTER_BASE = 10;
constexpr std::string_view HEX_DIGITS = "0123456789abcdef";

using Randomness = std::array<std::uint8_t, RANDOM_BYTES>;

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

std::uint64_t clampToTimestamp(Instant instant)
{
  const auto ms = epochMs(instant);
  if (ms < 0) {
    return 0;
  }
  const auto unsignedMs = static_cast<std::uint64_t>(ms);
  return unsignedMs > MAX_TIMESTAMP ? MAX_TIMESTAMP : unsignedMs;
}

std::uint16_t seedCounter(const Randomness& randomness)
{
  const auto high = static_cast<unsigned>(randomness[0]);
  const auto low = static_cast<unsigned>(randomness[1]);
  return static_cast<std::uint16_t>(((high << BITS_PER_BYTE) | low) &
                                    COUNTER_SEED_MASK);
}

struct UuidLayoutSpec
{
  std::uint64_t timestamp;
  std::uint16_t counter;
  const Randomness& randomness;
};

Uuid7::Bytes layout(UuidLayoutSpec spec)
{
  auto octets = Uuid7::Bytes{};
  const auto target = std::span{octets};
  const auto source = std::span{spec.randomness};
  for (auto index = std::size_t{0}; index < TIMESTAMP_BYTES; ++index) {
    const auto shift = (TIMESTAMP_BYTES - 1U - index) * BITS_PER_BYTE;
    target[index] = static_cast<std::uint8_t>(spec.timestamp >> shift);
  }
  const auto counterBits = static_cast<unsigned>(spec.counter);
  target[VERSION_BYTE] = static_cast<std::uint8_t>(
      (static_cast<unsigned>(VERSION_7) << HIGH_NIBBLE_SHIFT) |
      (counterBits >> BITS_PER_BYTE));
  target[VERSION_BYTE + 1U] =
      static_cast<std::uint8_t>(counterBits & LOW_BYTE_MASK);
  target[VARIANT_BYTE] = static_cast<std::uint8_t>(
      (static_cast<unsigned>(RFC_VARIANT) << VARIANT_SHIFT) |
      (static_cast<unsigned>(source[2]) & VARIANT_RANDOM_MASK));
  for (auto index = std::size_t{0}; index < RANDOM_TAIL_BYTES; ++index) {
    target[VARIANT_BYTE + 1U + index] = source[3U + index];
  }
  return octets;
}

id_detail::Uuid7Counter& processCounter()
{
  static id_detail::Uuid7Counter counter;
  return counter;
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

Uuid7 Uuid7::generate(const Clock& clock)
{
  const auto random = id_detail::RandomFill{id_detail::fillSecureRandom};
  return Uuid7{processCounter().next(
      id_detail::Uuid7Counter::Dependencies{.clock = clock, .random = random})};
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

namespace id_detail
{
Uuid7::Bytes Uuid7Counter::next(const Dependencies& dependencies)
{
  auto randomness = Randomness{};
  dependencies.random(randomness);
  const auto guard = std::scoped_lock{mutex_};
  const auto now = clampToTimestamp(dependencies.clock.now());
  if (!lastMs_ || now > *lastMs_) {
    lastMs_ = now;
    counter_ = seedCounter(randomness);
  }
  else if (counter_ < MAX_COUNTER) {
    ++counter_;
  }
  else {
    if (*lastMs_ >= MAX_TIMESTAMP) {
      std::abort();
    }
    lastMs_ = *lastMs_ + 1;
    counter_ = seedCounter(randomness);
  }
  return layout(UuidLayoutSpec{.timestamp = *lastMs_,
                               .counter = counter_,
                               .randomness = randomness});
}
}
}
