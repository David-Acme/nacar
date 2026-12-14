#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string>
#include <string_view>

using Catch::Generators::from_range;

namespace
{
struct Boundary
{
  std::string_view bytes;
  char32_t value;
  std::size_t size;
};

constexpr std::array<std::string_view, 16> VALID_SEQUENCES{
    "\x7F",
    "\xC2\x80",
    "\xDF\xBF",
    "\xE0\xA0\x80",
    "\xE0\xBF\xBF",
    "\xE1\x80\x80",
    "\xEC\xBF\xBF",
    "\xED\x9F\xBF",
    "\xEE\x80\x80",
    "\xEF\xBF\xBF",
    "\xF0\x90\x80\x80",
    "\xF0\xBF\xBF\xBF",
    "\xF1\x80\x80\x80",
    "\xF3\xBF\xBF\xBF",
    "\xF4\x80\x80\x80",
    "\xF4\x8F\xBF\xBF",
};

constexpr std::array<std::string_view, 28> INVALID_SEQUENCES{
    "\x80",
    "\xBF",
    "\xC0\x80",
    "\xC0\xAF",
    "\xC1\xBF",
    "\xE0\x80\x80",
    "\xE0\x9F\xBF",
    "\xED\xA0\x80",
    "\xED\xBF\xBF",
    "\xED\xA0\xBD",
    "\xF0\x80\x80\x80",
    "\xF0\x8F\xBF\xBF",
    "\xF4\x90\x80\x80",
    "\xF5\x80\x80\x80",
    "\xF8\x88\x80\x80\x80",
    "\xFE",
    "\xFF",
    "\xC0",
    "\xC3",
    "\xE2\x82",
    "\xEF\xBF",
    "\xF0\x9F\x98",
    "\xF4\x8F\xBF",
    "\xC3\xC3\xA9",
    "\xE2\x82\x41",
    "\xF0\x9F\x98\x41",
    "\xF4\x8F\xBF\xC0",
    "\xC0\x80\xC0\x80",
};

constexpr nacar::DecodedCodePoint MISSING{.value = 0, .size = 0};

struct InvalidCount
{
  std::string_view bytes;
  std::size_t count;
};

constexpr std::array<std::string_view, 2> VALID_PREFIX_INVALID_TAIL{
    "a\xFF",
    "\xE2\x82\xAC\x80",
};

constexpr std::array<InvalidCount, 7> INVALID_COUNTS{
    InvalidCount{.bytes = "\x80", .count = 1},
    InvalidCount{.bytes = "\xE2\x82", .count = 2},
    InvalidCount{.bytes = "a\xFF", .count = 2},
    InvalidCount{.bytes = "\xC0\x80", .count = 2},
    InvalidCount{.bytes = "\xED\xA0\x80", .count = 3},
    InvalidCount{.bytes = "\xE2\x82\xAC\x80", .count = 2},
    InvalidCount{.bytes = "\xF0\x9F\x98", .count = 3},
};

constexpr std::array<Boundary, 17> BOUNDARIES{
    Boundary{.bytes = "\xC2\x80", .value = 0x80, .size = 2},
    Boundary{.bytes = "\xDF\xBF", .value = 0x7FF, .size = 2},
    Boundary{.bytes = "\xE0\xA0\x80", .value = 0x800, .size = 3},
    Boundary{.bytes = "\xE0\xBF\xBF", .value = 0xFFF, .size = 3},
    Boundary{.bytes = "\xE1\x80\x80", .value = 0x1000, .size = 3},
    Boundary{.bytes = "\xEC\xBF\xBF", .value = 0xCFFF, .size = 3},
    Boundary{.bytes = "\xED\x9F\xBF", .value = 0xD7FF, .size = 3},
    Boundary{.bytes = "\xEE\x80\x80", .value = 0xE000, .size = 3},
    Boundary{.bytes = "\xEF\xBF\xBF", .value = 0xFFFF, .size = 3},
    Boundary{.bytes = "\xF0\x90\x80\x80", .value = 0x10000, .size = 4},
    Boundary{.bytes = "\xF0\xBF\xBF\xBF", .value = 0x3FFFF, .size = 4},
    Boundary{.bytes = "\xF1\x80\x80\x80", .value = 0x40000, .size = 4},
    Boundary{.bytes = "\xF3\xBF\xBF\xBF", .value = 0xFFFFF, .size = 4},
    Boundary{.bytes = "\xF4\x80\x80\x80", .value = 0x100000, .size = 4},
    Boundary{.bytes = "\xF4\x8F\xBF\xBF", .value = 0x10FFFF, .size = 4},
    Boundary{.bytes = "\x7F", .value = 0x7F, .size = 1},
    Boundary{.bytes = "a", .value = U'a', .size = 1},
};

bool referenceValid(std::string_view text)
{
  auto index = std::size_t{0};
  while (index < text.size()) {
    const auto lead =
        static_cast<std::uint32_t>(static_cast<unsigned char>(text[index]));
    auto width = std::size_t{0};
    auto value = std::uint32_t{0};
    auto minimum = std::uint32_t{0};
    if (lead < 0x80) {
      width = 1;
      value = lead;
    }
    else if (lead >= 0xC0 && lead < 0xE0) {
      width = 2;
      value = lead & 0x1FU;
      minimum = 0x80;
    }
    else if (lead >= 0xE0 && lead < 0xF0) {
      width = 3;
      value = lead & 0x0FU;
      minimum = 0x800;
    }
    else if (lead >= 0xF0 && lead < 0xF8) {
      width = 4;
      value = lead & 0x07U;
      minimum = 0x10000;
    }
    else {
      return false;
    }
    if (index + width > text.size()) {
      return false;
    }
    for (auto offset = std::size_t{1}; offset < width; ++offset) {
      const auto next = static_cast<std::uint32_t>(
          static_cast<unsigned char>(text[index + offset]));
      if ((next & 0xC0U) != 0x80U) {
        return false;
      }
      value = (value << 6U) | (next & 0x3FU);
    }
    if (value < minimum || value > 0x10FFFF ||
        (value >= 0xD800 && value <= 0xDFFF)) {
      return false;
    }
    index += width;
  }
  return true;
}

std::string encoded(char32_t value)
{
  auto out = std::string{};
  const auto result = nacar::appendUtf8(out, value);
  REQUIRE(result.has_value());
  return out;
}

}

TEST_CASE("isValidUtf8 accepts the empty text")
{
  CHECK(nacar::isValidUtf8(std::string_view{}));
}

TEST_CASE("isValidUtf8 accepts the NUL byte")
{
  CHECK(nacar::isValidUtf8(std::string_view{"\0", 1}));
}

TEST_CASE("isValidUtf8 accepts well-formed sequences at every row of Table 3-7")
{
  const auto sequence = GENERATE(from_range(VALID_SEQUENCES));

  CHECK(nacar::isValidUtf8(sequence));
}

TEST_CASE("isValidUtf8 accepts well-formed sequences in a longer text")
{
  CHECK(nacar::isValidUtf8("ascii \xC3\xB1 \xE2\x82\xAC \xF0\x9F\x98\x80 end"));
}

TEST_CASE("isValidUtf8 rejects ill-formed sequences")
{
  const auto sequence = GENERATE(from_range(INVALID_SEQUENCES));

  CHECK_FALSE(nacar::isValidUtf8(sequence));
}

TEST_CASE("isValidUtf8 agrees with an independent reference on every one- and "
          "two-byte text")
{
  auto mismatches = 0;
  for (auto first = 0; first < 256; ++first) {
    const auto single = std::string{static_cast<char>(first)};
    mismatches += nacar::isValidUtf8(single) != referenceValid(single) ? 1 : 0;
    for (auto second = 0; second < 256; ++second) {
      const auto pair =
          std::string{static_cast<char>(first), static_cast<char>(second)};
      mismatches += nacar::isValidUtf8(pair) != referenceValid(pair) ? 1 : 0;
    }
  }

  CHECK(mismatches == 0);
}

TEST_CASE("isValidUtf8 agrees with an independent reference on every "
          "three-byte text with a three-byte lead")
{
  auto mismatches = 0;
  for (auto first = 0xE0; first < 0xF0; ++first) {
    for (auto second = 0; second < 256; ++second) {
      for (auto third = 0; third < 256; ++third) {
        const auto text =
            std::string{static_cast<char>(first), static_cast<char>(second),
                        static_cast<char>(third)};
        mismatches += nacar::isValidUtf8(text) != referenceValid(text) ? 1 : 0;
      }
    }
  }

  CHECK(mismatches == 0);
}

TEST_CASE("isValidUtf8 agrees with an independent reference on seeded random "
          "four-byte texts")
{
  auto state = std::uint32_t{20261214U};
  const auto next = [&state] {
    state ^= state << 13U;
    state ^= state >> 17U;
    state ^= state << 5U;
    return state;
  };
  auto mismatches = 0;
  for (auto sample = 0; sample < 300000; ++sample) {
    auto text = std::string{};
    text.push_back(static_cast<char>(0xF0U + next() % 16U));
    for (auto index = 0; index < 3; ++index) {
      const auto byte =
          (next() & 1U) == 0U ? 0x80U + next() % 0x40U : next() % 256U;
      text.push_back(static_cast<char>(byte));
    }
    mismatches += nacar::isValidUtf8(text) != referenceValid(text) ? 1 : 0;
  }

  CHECK(mismatches == 0);
}

TEST_CASE("decodeUtf8 decodes the euro sign as U+20AC in three bytes")
{
  const auto decoded = nacar::decodeUtf8("\xE2\x82\xAC");

  CHECK(decoded.has_value());
  CHECK(decoded.value_or(MISSING).value == 0x20AC);
  CHECK(decoded.value_or(MISSING).size == 3);
}

TEST_CASE("decodeUtf8 decodes only the first code point")
{
  const auto decoded = nacar::decodeUtf8("\xC3\xA9!");

  CHECK(decoded.value_or(MISSING).value == 0xE9);
  CHECK(decoded.value_or(MISSING).size == 2);
}

TEST_CASE("decodeUtf8 decodes ASCII as one byte")
{
  const auto decoded = nacar::decodeUtf8("A");

  CHECK(decoded.value_or(MISSING).value == 0x41);
  CHECK(decoded.value_or(MISSING).size == 1);
}

TEST_CASE("decodeUtf8 decodes the NUL byte as U+0000 in one byte")
{
  const auto decoded = nacar::decodeUtf8(std::string_view{"\0", 1});

  CHECK(decoded.value_or(MISSING).value == 0);
  CHECK(decoded.value_or(MISSING).size == 1);
}

TEST_CASE("decodeUtf8 decodes both ends of every row of Table 3-7")
{
  const auto boundary = GENERATE(from_range(BOUNDARIES));

  const auto decoded = nacar::decodeUtf8(boundary.bytes);

  CHECK(decoded.value_or(MISSING).value == boundary.value);
  CHECK(decoded.value_or(MISSING).size == boundary.size);
}

TEST_CASE("decodeUtf8 returns nullopt for the empty text")
{
  CHECK_FALSE(nacar::decodeUtf8(std::string_view{}).has_value());
}

TEST_CASE("decodeUtf8 rejects ill-formed sequences")
{
  const auto sequence = GENERATE(from_range(INVALID_SEQUENCES));

  CHECK_FALSE(nacar::decodeUtf8(sequence).has_value());
}

TEST_CASE(
    "decodeUtf8 decodes the valid first code point before an ill-formed tail")
{
  const auto first = nacar::decodeUtf8("a\xFF");
  const auto euro = nacar::decodeUtf8("\xE2\x82\xAC\x80");

  CHECK(first.value_or(MISSING).value == U'a');
  CHECK(first.value_or(MISSING).size == 1);
  CHECK(euro.value_or(MISSING).value == 0x20AC);
  CHECK(euro.value_or(MISSING).size == 3);
}

TEST_CASE("isValidUtf8 rejects a valid prefix followed by an ill-formed byte")
{
  const auto sample = GENERATE(from_range(VALID_PREFIX_INVALID_TAIL));

  CHECK_FALSE(nacar::isValidUtf8(sample));
}

TEST_CASE("decodeUtf8 rejects a stray continuation byte")
{
  CHECK_FALSE(nacar::decodeUtf8("\x80\xBF\xBF").has_value());
}

TEST_CASE("countCodePoints counts the empty text as zero")
{
  CHECK(nacar::countCodePoints(std::string_view{}) == 0);
}

TEST_CASE("countCodePoints counts the code points of valid text")
{
  CHECK(nacar::countCodePoints("a\xC3\xB1\xE2\x82\xAC\xF0\x9F\x98\x80") == 4);
}

TEST_CASE("countCodePoints counts each invalid byte as one")
{
  const auto sample = GENERATE(from_range(INVALID_COUNTS));

  CHECK(nacar::countCodePoints(sample.bytes) == sample.count);
}

TEST_CASE("appendUtf8 writes ASCII as one byte")
{
  auto out = std::string{};

  REQUIRE(nacar::appendUtf8(out, U'A').has_value());

  CHECK(out == "A");
}

TEST_CASE("appendUtf8 writes U+0000 as a NUL byte")
{
  auto out = std::string{};

  REQUIRE(nacar::appendUtf8(out, U'\0').has_value());

  CHECK(out.size() == 1);
  CHECK(out == std::string_view{"\0", 1});
}

TEST_CASE("appendUtf8 writes both ends of every row of Table 3-7 in the "
          "shortest form")
{
  const auto boundary = GENERATE(from_range(BOUNDARIES));

  CHECK(encoded(boundary.value) == boundary.bytes);
}

TEST_CASE("appendUtf8 writes the first code point of each length as the Table "
          "3-7 lead byte")
{
  CHECK(encoded(0x80) == "\xC2\x80");
  CHECK(encoded(0x800) == "\xE0\xA0\x80");
  CHECK(encoded(0x10000) == "\xF0\x90\x80\x80");
}

TEST_CASE("appendUtf8 appends after the existing text")
{
  auto out = std::string{"x"};

  REQUIRE(nacar::appendUtf8(out, 0xE9).has_value());

  CHECK(out == "x\xC3\xA9");
}

TEST_CASE("appendUtf8 writes U+1F600 and decodes it back")
{
  const auto out = encoded(0x1F600);
  const auto decoded = nacar::decodeUtf8(out);

  CHECK(decoded.value_or(MISSING).value == 0x1F600);
  CHECK(decoded.value_or(MISSING).size == 4);
}

TEST_CASE("appendUtf8 rejects surrogates and values above U+10FFFF")
{
  const auto value =
      GENERATE(char32_t{0xD800}, char32_t{0xDBFF}, char32_t{0xDC00},
               char32_t{0xDFFF}, char32_t{0x110000}, char32_t{0x1FFFFF},
               char32_t{0xFFFFFFFF});
  auto out = std::string{"keep"};

  const auto result = nacar::appendUtf8(out, value);

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::text_errors::INVALID_CODE_POINT));
  CHECK(out == "keep");
}

TEST_CASE(
    "appendUtf8 round-trips every Unicode scalar value through decodeUtf8")
{
  auto mismatches = 0;
  auto out = std::string{};
  for (auto value = char32_t{0}; value <= 0x10FFFF; ++value) {
    if (value >= 0xD800 && value <= 0xDFFF) {
      continue;
    }
    out.clear();
    mismatches += nacar::appendUtf8(out, value).has_value() ? 0 : 1;
    const auto decoded = nacar::decodeUtf8(out);
    mismatches += decoded && decoded->value == value &&
                          decoded->size == out.size() && nacar::isValidUtf8(out)
                      ? 0
                      : 1;
  }

  CHECK(mismatches == 0);
}

TEST_CASE("the text error catalog pins the invalid code point code")
{
  CHECK(nacar::text_errors::INVALID_CODE_POINT.code ==
        "text.invalid-code-point");
}
