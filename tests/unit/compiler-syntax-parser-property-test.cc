#include "compiler/syntax/parser.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compilerSyntaxSwitchFiles.hxx"
#include "property-generators.hxx"
#include "property.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::syntax::ParseOutput;
using nacar::test_support::hexBytes;
using nacar::test_support::PropertySpec;
using nacar::test_support::Random;
using nacar::test_support::randomUtf8;
using nacar::test_support::TextShape;

constexpr auto SOUP_SEED = std::uint64_t{20261601};
constexpr auto MUTATION_SEED = std::uint64_t{20261602};
constexpr auto MAX_PIECES = std::size_t{80};
constexpr auto MAX_MUTATIONS = std::size_t{12};

std::vector<std::string> grammarPieces()
{
  return {
      "component ",
      "state ",
      "export ",
      "import ",
      "property ",
      "in ",
      "out ",
      "inout ",
      "private ",
      "callback ",
      "action ",
      "model ",
      "by ",
      "when ",
      "for ",
      "animate ",
      "with ",
      "id",
      "x",
      "root",
      "Rect",
      "true",
      "false",
      "12dp",
      "0",
      "1.5",
      "\"s\"",
      "\"a\\\\b\"",
      "\"open",
      ":",
      "<=>",
      "=",
      "==",
      "+",
      "-",
      "*",
      "/",
      "!",
      "&&",
      "||",
      "?",
      ".",
      ",",
      "(",
      ")",
      "{",
      "}",
      "\n",
      "\r\n",
      " ",
      "\t",
      "//c\n",
      "/* c */",
      "#",
      "\xEF\xBB\xBF",
      "\xC3\xA9",
      "\x80",
      "\xFF",
      "component A {\n",
  };
}

std::string randomSoup(Random& random)
{
  const auto pool = grammarPieces();
  auto text = std::string{};
  if (random.below(2) == 0) {
    text += "component A {\n  property x: bool = ";
  }
  const auto pieces = random.below(MAX_PIECES + 1);
  for (auto piece = std::size_t{0}; piece < pieces; ++piece) {
    text += pool[random.below(pool.size())];
  }
  if (random.below(4) == 0) {
    text += randomUtf8(random, TextShape{.maxPieces = 6, .allowInvalid = true});
  }
  return text;
}

std::string switchSource()
{
  const auto files = nacar::test::compilerSyntaxSwitchFiles();
  auto text = std::string{};
  for (const auto byte : files[0].bytes) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

std::string mutatedSwitch(Random& random)
{
  auto text = switchSource();
  const auto pool = grammarPieces();
  const auto mutations = 1 + random.below(MAX_MUTATIONS);
  for (auto mutation = std::size_t{0}; mutation < mutations; ++mutation) {
    const auto at = text.empty() ? std::size_t{0} : random.below(text.size());
    switch (random.below(4)) {
      case 0:
        if (!text.empty()) {
          text.erase(at, 1);
        }
        break;
      case 1:
        text.insert(at, pool[random.below(pool.size())]);
        break;
      case 2:
        if (!text.empty()) {
          text.replace(at, 1, pool[random.below(pool.size())]);
        }
        break;
      default:
        if (!text.empty()) {
          const auto length = 1 + random.below(text.size() - at);
          text.insert(at, text.substr(at, length));
        }
        break;
    }
  }
  return text;
}

std::optional<std::string> checkSource(const std::string& text)
{
  const auto output = nacar::syntax::parse(text);
  if (!output.has_value()) {
    return "parse refused a source of " + std::to_string(text.size()) +
           " bytes";
  }
  if (output->tree.root().text() != text) {
    return "the tree text differs from the source " + hexBytes(text);
  }
  if (output->diagnostics.size() > nacar::syntax::MAX_PARSE_DIAGNOSTICS) {
    return "more diagnostics than the cap for " + hexBytes(text);
  }
  auto previous = std::uint32_t{0};
  for (const auto& diagnostic : output->diagnostics) {
    if (diagnostic.code == nullptr) {
      return "a diagnostic has no code for " + hexBytes(text);
    }
    if (diagnostic.begin + diagnostic.length > text.size()) {
      return "a diagnostic points outside the source for " + hexBytes(text);
    }
    if (diagnostic.begin < previous) {
      return "diagnostics are not in source order for " + hexBytes(text);
    }
    previous = diagnostic.begin;
  }
  return std::nullopt;
}
}

TEST_CASE("parsing random grammar soup keeps the tree lossless and the "
          "diagnostics capped and ordered")
{
  nacar::test_support::checkProperty(PropertySpec{.name = "parser grammar soup",
                                                  .seed = SOUP_SEED,
                                                  .generate = randomSoup,
                                                  .check = checkSource});
}

TEST_CASE(
    "parsing mutated copies of the Switch example keeps the tree lossless "
    "and the diagnostics capped and ordered")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "parser mutated switch",
                   .seed = MUTATION_SEED,
                   .generate = mutatedSwitch,
                   .check = checkSource});
}
