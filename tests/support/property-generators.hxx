#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <nacar/base/id/uuid7.hxx>
#include <nacar/base/money/currency.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/test/seeded-random.hxx>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::test_support
{
using Random = nacar::test::SeededRandom;

inline constexpr auto MAX_INT64 = std::numeric_limits<std::int64_t>::max();
inline constexpr auto MIN_INT64 = std::numeric_limits<std::int64_t>::min();
inline constexpr auto MAX_UINT64 = std::numeric_limits<std::uint64_t>::max();

inline constexpr auto EDGE_INT64 =
    std::to_array<std::int64_t>({0,
                                 1,
                                 -1,
                                 2,
                                 -2,
                                 3,
                                 -3,
                                 10,
                                 -10,
                                 100,
                                 -100,
                                 999999999,
                                 -999999999,
                                 4294967295,
                                 -4294967296,
                                 1000000000000000000,
                                 -1000000000000000000,
                                 4611686018427387904,
                                 -4611686018427387904,
                                 9007199254740993,
                                 -9007199254740993,
                                 MAX_INT64,
                                 MAX_INT64 - 1,
                                 MAX_INT64 - 2,
                                 MIN_INT64,
                                 MIN_INT64 + 1,
                                 MIN_INT64 + 2});

inline std::int64_t signedWithBits(Random& random, std::uint64_t bits)
{
  const auto mask =
      bits == 0 ? std::uint64_t{0} : (MAX_UINT64 >> (std::uint64_t{64} - bits));
  const auto magnitude = random.next() & mask;
  if (random.below(2) == 0) {
    return static_cast<std::int64_t>(magnitude);
  }
  return static_cast<std::int64_t>(std::uint64_t{0} - magnitude);
}

inline std::int64_t edgeInt64(Random& random)
{
  const auto roll = random.below(10);
  if (roll < 4) {
    return EDGE_INT64.at(random.below(EDGE_INT64.size()));
  }
  if (roll < 7) {
    return signedWithBits(random, random.below(64));
  }
  return static_cast<std::int64_t>(random.next());
}

inline std::int64_t nonNegativeInt64(Random& random)
{
  return static_cast<std::int64_t>(
      static_cast<std::uint64_t>(edgeInt64(random)) &
      static_cast<std::uint64_t>(MAX_INT64));
}

inline std::int64_t positiveInt64(Random& random)
{
  const auto value = nonNegativeInt64(random);
  return value == 0 ? 1 : value;
}

inline constexpr auto CATALOG_CURRENCIES = std::to_array<nacar::Currency>(
    {nacar::currencies::ARS, nacar::currencies::BHD, nacar::currencies::BOB,
     nacar::currencies::BRL, nacar::currencies::CAD, nacar::currencies::CHF,
     nacar::currencies::CLF, nacar::currencies::CLP, nacar::currencies::CNY,
     nacar::currencies::COP, nacar::currencies::CRC, nacar::currencies::DOP,
     nacar::currencies::EUR, nacar::currencies::GBP, nacar::currencies::GTQ,
     nacar::currencies::HNL, nacar::currencies::HUF, nacar::currencies::INR,
     nacar::currencies::ISK, nacar::currencies::JOD, nacar::currencies::JPY,
     nacar::currencies::KRW, nacar::currencies::KWD, nacar::currencies::MXN,
     nacar::currencies::NIO, nacar::currencies::OMR, nacar::currencies::PAB,
     nacar::currencies::PEN, nacar::currencies::PYG, nacar::currencies::TND,
     nacar::currencies::USD, nacar::currencies::UYU, nacar::currencies::VES});

inline constexpr auto MAX_CATALOG_MINOR_UNITS = std::int32_t{18};

inline nacar::Currency scaleCurrency(std::int32_t minorUnits)
{
  return nacar::Currency{.code = "XTS", .minorUnits = minorUnits};
}

inline nacar::Currency randomCurrency(Random& random)
{
  const auto edgeScales = std::to_array<std::int32_t>({0, 1, 2, 3, 4, 17, 18});
  const auto roll = random.below(4);
  if (roll < 2) {
    return CATALOG_CURRENCIES.at(random.below(CATALOG_CURRENCIES.size()));
  }
  if (roll == 2) {
    return scaleCurrency(edgeScales.at(random.below(edgeScales.size())));
  }
  return scaleCurrency(static_cast<std::int32_t>(random.below(19)));
}

inline constexpr auto EDGE_YEARS = std::to_array<int>(
    {0,    1,    4,    99,   100,  399,  400,  1582, 1600, 1700, 1800, 1900,
     1969, 1970, 1971, 1999, 2000, 2001, 2100, 2400, 9996, 9997, 9998, 9999});

inline constexpr auto MAX_YEAR = 9999;

inline int randomYear(Random& random)
{
  if (random.below(10) < 3) {
    const auto base = EDGE_YEARS.at(random.below(EDGE_YEARS.size()));
    const auto shifted = base + static_cast<int>(random.below(3)) - 1;
    return std::clamp(shifted, 0, MAX_YEAR);
  }
  return static_cast<int>(random.below(static_cast<std::size_t>(MAX_YEAR) + 1));
}

inline nacar::CivilDate randomCivilDate(Random& random)
{
  const auto year = std::chrono::year{randomYear(random)};
  const auto month =
      random.below(4) == 0
          ? std::chrono::month{2}
          : std::chrono::month{static_cast<unsigned>(1 + random.below(12))};
  const auto last =
      std::chrono::year_month_day_last{year, std::chrono::month_day_last{month}}
          .day();
  const auto dayRoll = random.below(4);
  if (dayRoll == 0) {
    return nacar::CivilDate{year, month, std::chrono::day{1}};
  }
  if (dayRoll == 1) {
    return nacar::CivilDate{year, month, last};
  }
  const auto day = static_cast<unsigned>(
      1 + random.below(static_cast<std::size_t>(static_cast<unsigned>(last))));
  return nacar::CivilDate{year, month, std::chrono::day{day}};
}

inline std::int64_t epochMsOf(std::chrono::sys_days days)
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             days.time_since_epoch())
      .count();
}

inline std::int64_t firstSupportedMs()
{
  return epochMsOf(
      std::chrono::sys_days{std::chrono::year{0} / std::chrono::January / 1});
}

inline std::int64_t lastSupportedMs()
{
  return epochMsOf(std::chrono::sys_days{std::chrono::year{MAX_YEAR + 1} /
                                         std::chrono::January / 1}) -
         1;
}

inline nacar::Instant supportedInstant(Random& random)
{
  const auto first = firstSupportedMs();
  const auto last = lastSupportedMs();
  const auto roll = random.below(4);
  if (roll == 0) {
    return nacar::instantFromEpochMs(
        first + static_cast<std::int64_t>(random.below(4)));
  }
  if (roll == 1) {
    return nacar::instantFromEpochMs(
        last - static_cast<std::int64_t>(random.below(4)));
  }
  return nacar::instantFromEpochMs(random.between(first, last));
}

inline std::int64_t boundedDurationMs(Random& random)
{
  if (random.below(4) == 0) {
    const auto edgeDurations = std::to_array<std::int64_t>(
        {0, 1, -1, 999, -999, 1000, -1000, 86400000, -86400000});
    return edgeDurations.at(random.below(edgeDurations.size()));
  }
  return signedWithBits(random, random.below(63));
}

inline std::string encodeUtf8(char32_t value)
{
  auto out = std::string{};
  if (value < 0x80) {
    out.push_back(static_cast<char>(value));
  }
  else if (value < 0x800) {
    out.push_back(static_cast<char>(0xC0U | (value >> 6U)));
    out.push_back(static_cast<char>(0x80U | (value & 0x3FU)));
  }
  else if (value < 0x10000) {
    out.push_back(static_cast<char>(0xE0U | (value >> 12U)));
    out.push_back(static_cast<char>(0x80U | ((value >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (value & 0x3FU)));
  }
  else {
    out.push_back(static_cast<char>(0xF0U | (value >> 18U)));
    out.push_back(static_cast<char>(0x80U | ((value >> 12U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | ((value >> 6U) & 0x3FU)));
    out.push_back(static_cast<char>(0x80U | (value & 0x3FU)));
  }
  return out;
}

inline constexpr auto EDGE_CODE_POINTS =
    std::to_array<char32_t>({0x0000, 0x007F, 0x0080, 0x07FF, 0x0800, 0xD7FF,
                             0xE000, 0xFFFF, 0x10000, 0x10FFFF});

inline char32_t randomCodePoint(Random& random)
{
  if (random.below(3) == 0) {
    return EDGE_CODE_POINTS.at(random.below(EDGE_CODE_POINTS.size()));
  }
  const auto lows = std::to_array<std::uint64_t>({0x00, 0x80, 0x800, 0x10000});
  const auto highs =
      std::to_array<std::uint64_t>({0x7F, 0x7FF, 0xFFFF, 0x10FFFF});
  const auto cls = random.below(lows.size());
  auto value = lows.at(cls) +
               static_cast<std::uint64_t>(random.below(
                   static_cast<std::size_t>(highs.at(cls) - lows.at(cls) + 1)));
  if (value >= 0xD800 && value <= 0xDFFF) {
    value = value - 0xD800 + 0xE000;
  }
  return static_cast<char32_t>(value);
}

inline std::string hexBytes(std::string_view bytes)
{
  constexpr auto HEX_DIGITS = std::string_view{"0123456789ABCDEF"};
  auto out = std::string{};
  for (const auto byte : bytes) {
    const auto value = static_cast<unsigned>(static_cast<unsigned char>(byte));
    if (!out.empty()) {
      out.push_back(' ');
    }
    out.push_back(HEX_DIGITS[value >> 4U]);
    out.push_back(HEX_DIGITS[value & 0x0FU]);
  }
  return out;
}

inline std::string bytesOf(std::initializer_list<unsigned> values)
{
  auto out = std::string{};
  for (const auto value : values) {
    out.push_back(static_cast<char>(static_cast<unsigned char>(value)));
  }
  return out;
}

inline std::vector<std::string> invalidUtf8Sequences()
{
  return {
      bytesOf({0x80}),
      bytesOf({0xBF}),
      bytesOf({0xC0, 0x80}),
      bytesOf({0xC0, 0xAF}),
      bytesOf({0xC1, 0xBF}),
      bytesOf({0xC2}),
      bytesOf({0xE0, 0x80, 0x80}),
      bytesOf({0xE0, 0x9F, 0xBF}),
      bytesOf({0xE2, 0x82}),
      bytesOf({0xE2, 0x28, 0xA1}),
      bytesOf({0xED, 0xA0, 0x80}),
      bytesOf({0xED, 0xBF, 0xBF}),
      bytesOf({0xF0, 0x80, 0x80, 0x80}),
      bytesOf({0xF0, 0x8F, 0xBF, 0xBF}),
      bytesOf({0xF0, 0x9F, 0x98}),
      bytesOf({0xF0, 0x9F, 0x28, 0x80}),
      bytesOf({0xF4, 0x90, 0x80, 0x80}),
      bytesOf({0xF5, 0x80, 0x80, 0x80}),
      bytesOf({0xF7, 0xBF, 0xBF, 0xBF}),
      bytesOf({0xF8, 0x88, 0x80, 0x80, 0x80}),
      bytesOf({0xFE}),
      bytesOf({0xFF}),
  };
}

struct TextShape
{
  std::size_t maxPieces = 8;
  bool allowInvalid = false;
};

inline std::string randomUtf8(Random& random, TextShape shape)
{
  const auto invalid = invalidUtf8Sequences();
  auto text = std::string{};
  const auto pieces = random.below(shape.maxPieces + 1);
  for (auto piece = std::size_t{0}; piece < pieces; ++piece) {
    if (shape.allowInvalid && random.below(6) == 0) {
      text += invalid[random.below(invalid.size())];
    }
    else {
      text += encodeUtf8(randomCodePoint(random));
    }
  }
  return text;
}

struct PoolShape
{
  std::span<const char32_t> pool;
  std::size_t maxPieces = 8;
};

inline std::string poolText(Random& random, PoolShape shape)
{
  auto text = std::string{};
  const auto pieces = random.below(shape.maxPieces + 1);
  for (auto piece = std::size_t{0}; piece < pieces; ++piece) {
    text += encodeUtf8(shape.pool[random.below(shape.pool.size())]);
  }
  return text;
}

inline constexpr auto NORMALIZATION_POOL = std::to_array<char32_t>(
    {U'a',   U'A',   U'e',   U'Z',    0x00E9, 0x00C9, 0x0301, 0x0300,
     0x0308, 0x0327, 0x0303, 0x0323,  0x1100, 0x1161, 0x11A8, 0xAC00,
     0xD7A3, 0xFB01, 0x212B, 0x00C5,  0x1E9E, 0x00DF, 0x0130, 0x03A3,
     0x03C2, 0x03C3, 0xFF21, 0x1F600, 0x4E2D, 0x20AC});

struct CanonicalPair
{
  char32_t composed;
  std::array<char32_t, 2> decomposed;
};

inline constexpr auto CANONICAL_PAIRS = std::to_array<CanonicalPair>(
    {{.composed = 0x00E9, .decomposed = {U'e', 0x0301}},
     {.composed = 0x00C0, .decomposed = {U'A', 0x0300}},
     {.composed = 0x00F1, .decomposed = {U'n', 0x0303}},
     {.composed = 0x00C5, .decomposed = {U'A', 0x030A}}});

inline constexpr auto HANGUL_BASE = char32_t{0xAC00};
inline constexpr auto HANGUL_LAST = char32_t{0xD7A3};
inline constexpr auto HANGUL_VOWELS = std::uint32_t{21};
inline constexpr auto HANGUL_TRAILS = std::uint32_t{28};
inline constexpr auto HANGUL_LEADS_BASE = char32_t{0x1100};
inline constexpr auto HANGUL_VOWELS_BASE = char32_t{0x1161};
inline constexpr auto HANGUL_TRAILS_BASE = char32_t{0x11A7};

inline std::string decomposedHangul(char32_t syllable)
{
  const auto index = static_cast<std::uint32_t>(syllable - HANGUL_BASE);
  const auto lead = index / (HANGUL_VOWELS * HANGUL_TRAILS);
  const auto vowel = (index / HANGUL_TRAILS) % HANGUL_VOWELS;
  const auto trail = index % HANGUL_TRAILS;
  auto text = encodeUtf8(static_cast<char32_t>(HANGUL_LEADS_BASE + lead)) +
              encodeUtf8(static_cast<char32_t>(HANGUL_VOWELS_BASE + vowel));
  if (trail != 0) {
    text += encodeUtf8(static_cast<char32_t>(HANGUL_TRAILS_BASE + trail));
  }
  return text;
}

inline char32_t randomHangulSyllable(Random& random)
{
  const auto span = static_cast<std::size_t>(HANGUL_LAST - HANGUL_BASE) + 1;
  return static_cast<char32_t>(HANGUL_BASE +
                               static_cast<char32_t>(random.below(span)));
}

inline nacar::Uuid7::Bytes randomVersion7Bytes(Random& random)
{
  auto bytes = nacar::Uuid7::Bytes{};
  for (auto& byte : bytes) {
    byte = static_cast<std::uint8_t>(random.next());
  }
  const auto timestampRoll = random.below(5);
  if (timestampRoll == 0) {
    std::fill(bytes.begin(), bytes.begin() + 6, std::uint8_t{0});
  }
  else if (timestampRoll == 1) {
    std::fill(bytes.begin(), bytes.begin() + 6, std::uint8_t{0xFF});
  }
  bytes[6] = static_cast<std::uint8_t>((bytes[6] & 0x0FU) | 0x70U);
  bytes[8] = static_cast<std::uint8_t>((bytes[8] & 0x3FU) | 0x80U);
  return bytes;
}
}
