#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/line-index.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"
#include "property-generators.hxx"
#include "property.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/text/utf8.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::syntax::Diagnostic;
using nacar::syntax::Lexeme;
using nacar::syntax::TokenKind;
using nacar::test_support::hexBytes;
using nacar::test_support::PropertySpec;
using nacar::test_support::Random;
using nacar::test_support::randomUtf8;
using nacar::test_support::TextShape;

constexpr auto SOUP_SEED = std::uint64_t{20261501};
constexpr auto UTF8_SEED = std::uint64_t{20261502};
constexpr auto MAX_PIECES = std::size_t{40};
constexpr auto MAX_JUNK_BYTES = std::size_t{6};

std::vector<std::string> piecePool()
{
  return {
      "a",
      "Switch",
      "_x1",
      "import",
      "in",
      "true",
      "root",
      "theme",
      "0",
      "12",
      "0.5",
      "12px",
      "1.5e3",
      "3_x",
      "1.",
      ".5",
      "1.x",
      "\"s\"",
      "\"a\\\\b\"",
      "\"a\\nb\"",
      "\"abc",
      "\"\\\"\"",
      "<=>",
      "<=",
      "<",
      "==",
      "=",
      "!=",
      "!",
      "&&",
      "&",
      "||",
      "|",
      "?",
      ":",
      "+",
      "-",
      "*",
      "/",
      ".",
      ",",
      "(",
      ")",
      "{",
      "}",
      ">=",
      ">",
      " ",
      "\t",
      "\n",
      "\r\n",
      "\r",
      "// c",
      "/* c */",
      "/* open",
      "/**/",
      "#",
      "\xC3\xA9",
      "\xE2\x82\xAC",
      "\x80",
      "\xFF",
      std::string{"\0", 1},
      "\x7F",
  };
}

std::string randomPieces(Random& random)
{
  const auto pool = piecePool();
  auto text = std::string{};
  const auto pieces = random.below(MAX_PIECES + 1);
  for (auto piece = std::size_t{0}; piece < pieces; ++piece) {
    text += pool[random.below(pool.size())];
  }
  return text;
}

std::string randomJunk(Random& random)
{
  auto text = std::string{};
  const auto count = random.below(MAX_JUNK_BYTES + 1);
  for (auto index = std::size_t{0}; index < count; ++index) {
    text.push_back(static_cast<char>(random.below(256)));
  }
  return text;
}

std::string randomSource(Random& random)
{
  if (random.below(3) == 0) {
    return randomUtf8(random, TextShape{.maxPieces = 24, .allowInvalid = true});
  }
  auto text = randomPieces(random);
  if (random.below(4) == 0) {
    text += randomJunk(random);
  }
  if (random.below(4) == 0) {
    text += randomUtf8(random, TextShape{.maxPieces = 4, .allowInvalid = true});
  }
  return text;
}

bool overlapsError(const Lexeme& lexeme,
                   const std::vector<Diagnostic>& diagnostics)
{
  for (const auto& diagnostic : diagnostics) {
    if (diagnostic.begin >= lexeme.begin &&
        diagnostic.begin < lexeme.begin + lexeme.length) {
      return true;
    }
  }
  return false;
}

std::optional<std::string> checkSource(const std::string& text)
{
  const auto lexed = nacar::syntax::lex(text);
  if (!lexed.has_value()) {
    return "lex refused a source of " + std::to_string(text.size()) + " bytes";
  }
  const auto& output = *lexed;
  auto expected = std::uint32_t{0};
  for (const auto& lexeme : output.lexemes) {
    if (lexeme.begin != expected) {
      return "lexemes leave a gap or overlap at offset " +
             std::to_string(expected) + " of " + hexBytes(text);
    }
    expected += lexeme.length;
  }
  if (expected != text.size() || output.lexemes.empty() ||
      output.lexemes.back().kind != TokenKind::eof) {
    return "lexemes do not end with one end of file token covering " +
           hexBytes(text);
  }
  for (const auto& diagnostic : output.diagnostics) {
    if (diagnostic.code == nullptr ||
        diagnostic.begin + diagnostic.length > text.size()) {
      return "a diagnostic points outside the source for " + hexBytes(text);
    }
  }
  for (const auto& lexeme : output.lexemes) {
    if (lexeme.kind == TokenKind::error &&
        !overlapsError(lexeme, output.diagnostics)) {
      return "an error token has no diagnostic inside it for " + hexBytes(text);
    }
    const auto piece =
        std::string_view{text}.substr(lexeme.begin, lexeme.length);
    if (lexeme.kind == TokenKind::string && !nacar::isValidUtf8(piece)) {
      return "a string token holds invalid UTF-8 for " + hexBytes(text);
    }
    if (lexeme.kind == TokenKind::identifier) {
      for (const auto value : piece) {
        const auto byte = static_cast<unsigned char>(value);
        const auto letter = (byte >= 'a' && byte <= 'z') ||
                            (byte >= 'A' && byte <= 'Z') || byte == '_';
        const auto digit = byte >= '0' && byte <= '9';
        if (!letter && !digit) {
          return "an identifier holds a byte outside ASCII letters, digits and "
                 "underscore for " +
                 hexBytes(text);
        }
      }
    }
    if (lexeme.kind != TokenKind::error && lexeme.kind != TokenKind::eof) {
      const auto alone = nacar::syntax::lex(piece);
      if (!alone.has_value() || alone->lexemes.size() != 2 ||
          alone->lexemes[0].kind != lexeme.kind ||
          alone->lexemes[0].length != lexeme.length) {
        return "a token does not lex to itself when its text is lexed alone: " +
               hexBytes(piece);
      }
    }
  }
  const auto tree = nacar::syntax::buildTokenList(text, output.lexemes);
  if (!tree.has_value()) {
    return "the token list does not reproduce the source " + hexBytes(text);
  }
  if (tree->root().text() != text) {
    return "the tree text differs from the source " + hexBytes(text);
  }
  const auto lines = nacar::syntax::LineIndex{text};
  for (const auto& lexeme : output.lexemes) {
    if (!lines.lineColumnOf(lexeme.begin).has_value()) {
      return "a token begin has no line and column " + hexBytes(text);
    }
  }
  auto newlines = std::uint32_t{1};
  for (const auto value : text) {
    if (value == '\n') {
      ++newlines;
    }
  }
  const auto last = lines.lineColumnOf(static_cast<std::uint32_t>(text.size()));
  if (!last.has_value() || last->line != newlines ||
      lines.lineCount() != newlines) {
    return "the end of the source is on the wrong line for " + hexBytes(text);
  }
  return std::nullopt;
}
}

TEST_CASE(
    "lexing random token soup keeps every byte, diagnostic and tree consistent")
{
  nacar::test_support::checkProperty(PropertySpec{.name = "syntax token soup",
                                                  .seed = SOUP_SEED,
                                                  .generate = randomSource,
                                                  .check = checkSource});
}

TEST_CASE("lexing random bytes and UTF-8 keeps every byte, diagnostic and tree "
          "consistent")
{
  nacar::test_support::checkProperty(
      PropertySpec{.name = "syntax random bytes",
                   .seed = UTF8_SEED,
                   .generate =
                       [](Random& random) {
                         return randomJunk(random) +
                                randomUtf8(random,
                                           TextShape{.maxPieces = 8,
                                                     .allowInvalid = true});
                       },
                   .check = checkSource});
}
