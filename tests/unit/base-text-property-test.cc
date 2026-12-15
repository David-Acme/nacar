#include "property-generators.hxx"
#include "property.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/normalize.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <nacar/base/text/utf8.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::test_support::CANONICAL_PAIRS;
using nacar::test_support::decomposedHangul;
using nacar::test_support::encodeUtf8;
using nacar::test_support::hexBytes;
using nacar::test_support::invalidUtf8Sequences;
using nacar::test_support::NORMALIZATION_POOL;
using nacar::test_support::PoolShape;
using nacar::test_support::poolText;
using nacar::test_support::PropertySpec;
using nacar::test_support::Random;
using nacar::test_support::randomCodePoint;
using nacar::test_support::randomHangulSyllable;
using nacar::test_support::randomUtf8;
using nacar::test_support::TextShape;

constexpr auto CODE_POINTS_SEED = std::uint64_t{20261311};
constexpr auto BYTES_SEED = std::uint64_t{20261312};
constexpr auto INVALID_SEED = std::uint64_t{20261313};
constexpr auto NFC_SEED = std::uint64_t{20261314};
constexpr auto CANONICAL_SEED = std::uint64_t{20261315};
constexpr auto FOLD_SEED = std::uint64_t{20261316};
constexpr auto MAX_CODE_POINTS = std::size_t{12};
constexpr auto MAX_RANDOM_BYTES = std::size_t{8};
constexpr auto MAX_PIECES = std::size_t{10};
constexpr auto MAX_EDGE_PIECES = std::size_t{4};

struct CodePointsCase
{
  std::vector<char32_t> values;
};

CodePointsCase randomCodePoints(Random& random)
{
  auto values = std::vector<char32_t>{};
  const auto count = random.below(MAX_CODE_POINTS + 1);
  for (auto index = std::size_t{0}; index < count; ++index) {
    values.push_back(randomCodePoint(random));
  }
  return CodePointsCase{.values = std::move(values)};
}

std::string referenceEncoding(const std::vector<char32_t>& values)
{
  auto text = std::string{};
  for (const auto value : values) {
    text += encodeUtf8(value);
  }
  return text;
}

std::optional<std::string> checkCodePoints(const CodePointsCase& input)
{
  const auto text = referenceEncoding(input.values);
  auto appended = std::string{};
  for (const auto value : input.values) {
    const auto result = nacar::appendUtf8(appended, value);
    if (!result.has_value()) {
      return "appendUtf8 rejected a valid code point in " + hexBytes(text);
    }
  }
  if (appended != text) {
    return "appendUtf8 must write the UTF-8 bytes of each code point: " +
           hexBytes(text) + " versus " + hexBytes(appended);
  }
  if (!nacar::isValidUtf8(text)) {
    return "isValidUtf8 rejected well-formed text " + hexBytes(text);
  }
  if (nacar::countCodePoints(text) != input.values.size()) {
    return "countCodePoints must count every code point of " + hexBytes(text);
  }
  auto remaining = std::string_view{text};
  for (const auto value : input.values) {
    const auto decoded = nacar::decodeUtf8(remaining);
    if (!decoded.has_value() || decoded->value != value ||
        decoded->size != encodeUtf8(value).size()) {
      return "decodeUtf8 must read back code point " +
             std::to_string(static_cast<std::uint32_t>(value)) + " from " +
             hexBytes(text);
    }
    remaining.remove_prefix(decoded->size);
  }
  if (!remaining.empty() || nacar::decodeUtf8(remaining).has_value()) {
    return "decodeUtf8 must return nullopt at the end of " + hexBytes(text);
  }
  return std::nullopt;
}

std::string randomBytes(Random& random)
{
  auto bytes = std::string{};
  const auto length = random.below(MAX_RANDOM_BYTES + 1);
  for (auto index = std::size_t{0}; index < length; ++index) {
    const auto roll = random.below(8);
    auto value = std::uint32_t{0};
    if (roll < 3) {
      value = 0x80U + static_cast<std::uint32_t>(random.below(0x40));
    }
    else if (roll < 5) {
      value = 0xC0U + static_cast<std::uint32_t>(random.below(0x40));
    }
    else {
      value = static_cast<std::uint32_t>(random.below(0x100));
    }
    bytes.push_back(static_cast<char>(static_cast<unsigned char>(value)));
  }
  return bytes;
}

struct BytesCase
{
  std::string bytes;
};

std::optional<std::string> checkBytes(const BytesCase& input)
{
  const auto& text = input.bytes;
  auto remaining = std::string_view{text};
  auto decodedAll = std::string{};
  auto codePoints = std::size_t{0};
  auto sequentiallyValid = true;
  while (!remaining.empty()) {
    const auto decoded = nacar::decodeUtf8(remaining);
    if (!decoded.has_value()) {
      sequentiallyValid = false;
      break;
    }
    const auto appended = nacar::appendUtf8(decodedAll, decoded->value);
    if (!appended.has_value()) {
      return "decodeUtf8 returned a value that appendUtf8 rejects in " +
             hexBytes(text);
    }
    remaining.remove_prefix(decoded->size);
    ++codePoints;
  }
  if (nacar::isValidUtf8(text) != sequentiallyValid) {
    return "isValidUtf8 disagrees with decodeUtf8 for " + hexBytes(text);
  }
  if (sequentiallyValid) {
    if (decodedAll != text) {
      return "decodeUtf8 then appendUtf8 must give back the same bytes: " +
             hexBytes(text) + " versus " + hexBytes(decodedAll);
    }
    if (nacar::countCodePoints(text) != codePoints) {
      return "countCodePoints disagrees with decodeUtf8 for " + hexBytes(text);
    }
    if (!nacar::normalizeNfc(text).has_value()) {
      return "normalizeNfc must accept well-formed text " + hexBytes(text);
    }
  }
  else if (const auto composed = nacar::normalizeNfc(text);
           composed.has_value() ||
           !nacar::is(composed.error(), nacar::text_errors::INVALID_UTF8)) {
    return "normalizeNfc must reject ill-formed text with INVALID_UTF8: " +
           hexBytes(text);
  }
  return std::nullopt;
}

struct RejectionCase
{
  std::string prefix;
  std::string invalid;
  std::string suffix;
};

RejectionCase randomRejection(Random& random)
{
  const auto invalid = invalidUtf8Sequences();
  return RejectionCase{.prefix =
                           randomUtf8(random,
                                      TextShape{.maxPieces = MAX_EDGE_PIECES}),
                       .invalid = invalid[random.below(invalid.size())],
                       .suffix =
                           randomUtf8(random,
                                      TextShape{.maxPieces = MAX_EDGE_PIECES})};
}

std::optional<std::string> checkRejection(const RejectionCase& input)
{
  const auto text = input.prefix + input.invalid + input.suffix;
  if (nacar::isValidUtf8(text)) {
    return "isValidUtf8 accepted an ill-formed sequence " +
           hexBytes(input.invalid) + " in " + hexBytes(text);
  }
  auto remaining = std::string_view{text};
  auto consumed = std::size_t{0};
  while (!remaining.empty()) {
    const auto decoded = nacar::decodeUtf8(remaining);
    if (!decoded.has_value()) {
      break;
    }
    consumed += decoded->size;
    remaining.remove_prefix(decoded->size);
  }
  if (consumed != input.prefix.size()) {
    return "decoding must stop at the ill-formed sequence " +
           hexBytes(input.invalid) + " in " + hexBytes(text);
  }
  const auto normalized = nacar::normalizeNfc(text);
  if (normalized.has_value() ||
      !nacar::is(normalized.error(), nacar::text_errors::INVALID_UTF8)) {
    return "normalizeNfc must reject " + hexBytes(text) + " with INVALID_UTF8";
  }
  const auto folded = nacar::foldCase(text);
  if (folded.has_value() ||
      !nacar::is(folded.error(), nacar::text_errors::INVALID_UTF8)) {
    return "foldCase must reject " + hexBytes(text) + " with INVALID_UTF8";
  }
  return std::nullopt;
}

struct NormalizeCase
{
  std::string text;
};

NormalizeCase randomNormalizeCase(Random& random)
{
  return NormalizeCase{
      .text = poolText(random, PoolShape{.pool = NORMALIZATION_POOL,
                                         .maxPieces = MAX_PIECES})};
}

std::optional<std::string> checkNfc(const NormalizeCase& input)
{
  const auto composed = nacar::normalizeNfc(input.text);
  if (!composed.has_value()) {
    return "normalizeNfc must accept well-formed text " + hexBytes(input.text);
  }
  if (!nacar::isValidUtf8(*composed)) {
    return "normalizeNfc must return well-formed text for " +
           hexBytes(input.text);
  }
  const auto again = nacar::normalizeNfc(*composed);
  if (!again.has_value() || *again != *composed) {
    return "normalizeNfc must be idempotent for " + hexBytes(input.text);
  }
  return std::nullopt;
}

struct CanonicalCase
{
  std::string decomposed;
  std::string composed;
};

CanonicalCase randomCanonical(Random& random)
{
  if (random.below(2) == 0) {
    const auto pair = CANONICAL_PAIRS.at(random.below(CANONICAL_PAIRS.size()));
    return CanonicalCase{.decomposed = encodeUtf8(pair.decomposed[0]) +
                                       encodeUtf8(pair.decomposed[1]),
                         .composed = encodeUtf8(pair.composed)};
  }
  const auto syllable = randomHangulSyllable(random);
  return CanonicalCase{.decomposed = decomposedHangul(syllable),
                       .composed = encodeUtf8(syllable)};
}

std::optional<std::string> checkCanonical(const CanonicalCase& input)
{
  const auto result = nacar::normalizeNfc(input.decomposed);
  if (!result.has_value() || *result != input.composed) {
    return "normalizeNfc must compose " + hexBytes(input.decomposed) +
           " into " + hexBytes(input.composed);
  }
  return std::nullopt;
}

std::optional<std::string> checkFold(const NormalizeCase& input)
{
  const auto folded = nacar::foldCase(input.text);
  if (!folded.has_value()) {
    return "foldCase must accept well-formed text " + hexBytes(input.text);
  }
  if (!nacar::isValidUtf8(*folded)) {
    return "foldCase must return well-formed text for " + hexBytes(input.text);
  }
  const auto again = nacar::foldCase(*folded);
  if (!again.has_value() || *again != *folded) {
    return "foldCase must be idempotent for " + hexBytes(input.text);
  }
  return std::nullopt;
}
}

TEST_CASE("UTF-8 encoding and decoding round trip every code point length")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "utf8 code point round trip",
                   .seed = CODE_POINTS_SEED,
                   .generate = randomCodePoints,
                   .check = checkCodePoints});
}

TEST_CASE("UTF-8 validation agrees with sequential decoding on random bytes")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "utf8 validation",
                   .seed = BYTES_SEED,
                   .generate =
                       [](Random& random) {
                         return BytesCase{.bytes = randomBytes(random)};
                       },
                   .check = checkBytes});
}

TEST_CASE("UTF-8 decoding rejects every ill-formed sequence between valid text")
{
  nacar::test_support::checkProperty(PropertySpec{.name = "utf8 rejection",
                                                  .seed = INVALID_SEED,
                                                  .generate = randomRejection,
                                                  .check = checkRejection});
}

TEST_CASE("normalizeNfc of valid text is valid and idempotent")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "nfc idempotence",
                   .seed = NFC_SEED,
                   .generate = randomNormalizeCase,
                   .check = checkNfc});
}

TEST_CASE("normalizeNfc composes canonical pairs and Hangul jamo")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "nfc canonical composition",
                   .seed = CANONICAL_SEED,
                   .generate = randomCanonical,
                   .check = checkCanonical});
}

TEST_CASE("foldCase of valid text is valid and idempotent")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "foldCase idempotence",
                   .seed = FOLD_SEED,
                   .generate = randomNormalizeCase,
                   .check = checkFold});
}
