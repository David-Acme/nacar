#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/id/id-errors.hxx>
#include <nacar/base/id/uuid7.hxx>
#include <nacar/base/time/instant.hxx>
#include <string>
#include <string_view>

namespace
{
constexpr std::string_view RFC_TEXT = "017F22E2-79B0-7CC3-98C4-DC0C0C07398F";
constexpr std::string_view RFC_LOWER_TEXT =
    "017f22e2-79b0-7cc3-98c4-dc0c0c07398f";
constexpr std::int64_t RFC_EPOCH_MS = 1645557742000;
constexpr std::int64_t MAX_TIMESTAMP_MS = 281474976710655;
constexpr std::size_t TEXT_LENGTH = 36;

nacar::Uuid7::Bytes rfcBytes()
{
  return nacar::Uuid7::Bytes{0x01, 0x7F, 0x22, 0xE2, 0x79, 0xB0, 0x7C, 0xC3,
                             0x98, 0xC4, 0xDC, 0x0C, 0x0C, 0x07, 0x39, 0x8F};
}

bool isHyphenPosition(std::size_t position)
{
  return position == 8 || position == 13 || position == 18 || position == 23;
}
}

TEST_CASE("parse reads the RFC 9562 example as its bytes and timestamp")
{
  const auto parsed = nacar::Uuid7::parse(RFC_TEXT);

  REQUIRE(parsed.has_value());
  CHECK(parsed->bytes() == rfcBytes());
  CHECK(nacar::epochMs(parsed->timestamp()) == RFC_EPOCH_MS);
}

TEST_CASE("parse reads upper case hexadecimal the same as lower case")
{
  const auto upper = nacar::Uuid7::parse(RFC_TEXT);
  const auto lower = nacar::Uuid7::parse(RFC_LOWER_TEXT);

  REQUIRE(upper.has_value());
  REQUIRE(lower.has_value());
  CHECK(*upper == *lower);
}

TEST_CASE("toString writes the lowercase canonical form of the RFC example")
{
  const auto parsed = nacar::Uuid7::parse(RFC_TEXT);

  REQUIRE(parsed.has_value());
  CHECK(parsed->toString() == RFC_LOWER_TEXT);
}

TEST_CASE("parse rejects a version 4 UUID with NOT_VERSION_7")
{
  const auto parsed =
      nacar::Uuid7::parse("f47ac10b-58cc-4372-a567-0e02b2c3d479");

  REQUIRE(!parsed.has_value());
  CHECK(nacar::is(parsed.error(), nacar::id_errors::NOT_VERSION_7));
}

TEST_CASE("parse rejects text that is not the 8-4-4-4-12 form")
{
  const auto malformed =
      std::array<std::string_view,
                 9>{"",
                    "017f22e2-79b0-7cc3-98c4-dc0c0c0739",
                    "017f22e2-79b0-7cc3-98c4-dc0c0c07398fa",
                    "017f22e279b07cc398c4dc0c0c07398f",
                    "017f22e2-79b0-7cc3-98c4-dc0c0c07398f ",
                    " 017f22e2-79b0-7cc3-98c4-dc0c0c07398f",
                    "urn:uuid:017f22e2-79b0-7cc3-98c4-dc0c0c07398f",
                    "{017f22e2-79b0-7cc3-98c4-dc0c0c07398f}",
                    "017f22e2-79b0-7cc3-98c4-dc0c0c0739\xC3\xA9"};

  for (const auto text : malformed) {
    const auto parsed = nacar::Uuid7::parse(text);
    CHECK(!parsed.has_value());
    CHECK(nacar::is(parsed.error(), nacar::id_errors::INVALID_UUID));
  }
}

TEST_CASE("parse rejects every non hexadecimal character at a digit position")
{
  const auto hostile =
      std::array<char, 9>{'g', 'G', '/', ':', '@', '`', ' ', '+', '\0'};

  for (auto position = std::size_t{0}; position < TEXT_LENGTH; ++position) {
    if (isHyphenPosition(position)) {
      continue;
    }
    for (const auto replacement : hostile) {
      auto text = std::string{RFC_TEXT};
      text[position] = replacement;
      const auto parsed = nacar::Uuid7::parse(text);
      CHECK(!parsed.has_value());
      CHECK(nacar::is(parsed.error(), nacar::id_errors::INVALID_UUID));
    }
  }
}

TEST_CASE("parse rejects a hyphen replaced by any other character")
{
  const auto replacements = std::array<char, 4>{'0', 'a', 'g', ' '};

  for (const auto position : {8, 13, 18, 23}) {
    for (const auto replacement : replacements) {
      auto text = std::string{RFC_TEXT};
      text[static_cast<std::size_t>(position)] = replacement;
      const auto parsed = nacar::Uuid7::parse(text);
      CHECK(!parsed.has_value());
      CHECK(nacar::is(parsed.error(), nacar::id_errors::INVALID_UUID));
    }
  }
}

TEST_CASE("parse accepts every hexadecimal digit at a digit position")
{
  const auto digits = std::string_view{"0123456789abcdefABCDEF"};

  for (const auto digit : digits) {
    auto text = std::string{RFC_TEXT};
    text[0] = digit;
    const auto parsed = nacar::Uuid7::parse(text);

    REQUIRE(parsed.has_value());
    const auto lowered = parsed->toString();
    CHECK(lowered[0] == static_cast<char>(digit >= 'A' && digit <= 'F'
                                              ? digit - 'A' + 'a'
                                              : digit));
  }
}

TEST_CASE("fromBytes accepts only version 7 and reports other versions")
{
  for (auto version = 0U; version < 16U; ++version) {
    auto bytes = rfcBytes();
    bytes[6] = static_cast<std::uint8_t>((version << 4U) | 0x0CU);
    const auto result = nacar::Uuid7::fromBytes(bytes);

    if (version == 7U) {
      CHECK(result.has_value());
    }
    else {
      REQUIRE(!result.has_value());
      CHECK(nacar::is(result.error(), nacar::id_errors::NOT_VERSION_7));
    }
  }
}

TEST_CASE("fromBytes accepts only the RFC 9562 variant 0b10")
{
  for (auto octet = 0U; octet < 256U; ++octet) {
    auto bytes = rfcBytes();
    bytes[8] = static_cast<std::uint8_t>(octet);
    const auto result = nacar::Uuid7::fromBytes(bytes);

    if ((octet >> 6U) == 0b10U) {
      CHECK(result.has_value());
    }
    else {
      REQUIRE(!result.has_value());
      CHECK(nacar::is(result.error(), nacar::id_errors::INVALID_UUID));
    }
  }
}

TEST_CASE("fromBytes checks the version before the variant")
{
  auto bytes = rfcBytes();
  bytes[6] = 0x40;
  bytes[8] = 0x00;
  const auto result = nacar::Uuid7::fromBytes(bytes);

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::id_errors::NOT_VERSION_7));
}

TEST_CASE("fromBytes and parse produce the same id for the RFC example")
{
  const auto fromBytes = nacar::Uuid7::fromBytes(rfcBytes());
  const auto parsed = nacar::Uuid7::parse(RFC_TEXT);

  REQUIRE(fromBytes.has_value());
  REQUIRE(parsed.has_value());
  CHECK(*fromBytes == *parsed);
}

TEST_CASE("timestamp reads the 48 bit millisecond field at both extremes")
{
  auto zero = rfcBytes();
  zero.fill(0x00);
  zero[6] = 0x70;
  zero[8] = 0x80;
  auto maximum = rfcBytes();
  maximum.fill(0xFF);
  maximum[6] = 0x7F;
  maximum[8] = 0xBF;

  const auto earliest = nacar::Uuid7::fromBytes(zero);
  const auto latest = nacar::Uuid7::fromBytes(maximum);

  REQUIRE(earliest.has_value());
  REQUIRE(latest.has_value());
  CHECK(nacar::epochMs(earliest->timestamp()) == 0);
  CHECK(nacar::epochMs(latest->timestamp()) == MAX_TIMESTAMP_MS);
}

TEST_CASE("toString writes all zero and all one fields in canonical form")
{
  auto zero = rfcBytes();
  zero.fill(0x00);
  zero[6] = 0x70;
  zero[8] = 0x80;
  auto ones = rfcBytes();
  ones.fill(0xFF);
  ones[6] = 0x7F;
  ones[8] = 0xBF;

  const auto earliest = nacar::Uuid7::fromBytes(zero);
  const auto latest = nacar::Uuid7::fromBytes(ones);

  REQUIRE(earliest.has_value());
  REQUIRE(latest.has_value());
  CHECK(earliest->toString() == "00000000-0000-7000-8000-000000000000");
  CHECK(latest->toString() == "ffffffff-ffff-7fff-bfff-ffffffffffff");
}

TEST_CASE("ids sort by timestamp, then by counter, then by random bits")
{
  const auto base = nacar::Uuid7::fromBytes(rfcBytes());
  auto laterTime = rfcBytes();
  laterTime[5] = 0xB1;
  auto laterCounter = rfcBytes();
  laterCounter[7] = 0xC4;
  auto laterRandom = rfcBytes();
  laterRandom[15] = 0x90;

  REQUIRE(base.has_value());
  const auto timeLater = nacar::Uuid7::fromBytes(laterTime);
  const auto counterLater = nacar::Uuid7::fromBytes(laterCounter);
  const auto randomLater = nacar::Uuid7::fromBytes(laterRandom);

  REQUIRE(timeLater.has_value());
  REQUIRE(counterLater.has_value());
  REQUIRE(randomLater.has_value());
  CHECK(*base < *timeLater);
  CHECK(*base < *counterLater);
  CHECK(*base < *randomLater);
  CHECK(*timeLater > *counterLater);
  CHECK(*base == *base);
  CHECK(*base != *timeLater);
}

TEST_CASE("equal ids hash equally and changing any byte changes the hash")
{
  const auto original = nacar::Uuid7::fromBytes(rfcBytes());
  const auto same = nacar::Uuid7::parse(RFC_TEXT);
  REQUIRE(original.has_value());
  REQUIRE(same.has_value());

  const auto hasher = std::hash<nacar::Uuid7>{};
  CHECK(hasher(*original) == hasher(*same));

  auto altered = rfcBytes();
  for (auto& octet : altered) {
    octet = static_cast<std::uint8_t>(octet ^ 0x01U);
    const auto flipped = nacar::Uuid7::fromBytes(altered);

    REQUIRE(flipped.has_value());
    CHECK(hasher(*flipped) != hasher(*original));
    octet = static_cast<std::uint8_t>(octet ^ 0x01U);
  }
}
