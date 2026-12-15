#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/syntax-errors.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::ErrorDefinition;
using nacar::syntax::Diagnostic;
using nacar::syntax::Lexeme;
using nacar::syntax::LexOutput;
using nacar::syntax::TokenKind;

struct ExpectedLexeme
{
  TokenKind kind;
  std::uint32_t begin;
  std::uint32_t length;
};

struct ExpectedDiagnostic
{
  const ErrorDefinition* code;
  std::uint32_t begin;
  std::uint32_t length;
};

LexOutput lexed(std::string_view source)
{
  auto result = nacar::syntax::lex(source);
  REQUIRE(result.has_value());
  return std::move(*result);
}

std::string bytes(std::initializer_list<unsigned char> values)
{
  auto out = std::string{};
  for (const auto value : values) {
    out.push_back(static_cast<char>(value));
  }
  return out;
}

void requireLexemes(const LexOutput& output,
                    std::initializer_list<ExpectedLexeme> expected)
{
  REQUIRE(output.lexemes.size() == expected.size());
  auto index = std::size_t{0};
  for (const auto& want : expected) {
    const auto& got = output.lexemes[index];
    CHECK(got.kind == want.kind);
    CHECK(got.begin == want.begin);
    CHECK(got.length == want.length);
    ++index;
  }
}

void requireDiagnostics(const LexOutput& output,
                        std::initializer_list<ExpectedDiagnostic> expected)
{
  REQUIRE(output.diagnostics.size() == expected.size());
  auto index = std::size_t{0};
  for (const auto& want : expected) {
    const auto& got = output.diagnostics[index];
    CHECK(got.code == want.code);
    CHECK(got.begin == want.begin);
    CHECK(got.length == want.length);
    ++index;
  }
}

void requireSingleToken(std::string_view source, TokenKind kind)
{
  const auto output = lexed(source);
  requireLexemes(output, {{kind, 0, static_cast<std::uint32_t>(source.size())},
                          {TokenKind::eof,
                           static_cast<std::uint32_t>(source.size()), 0}});
  CHECK(output.diagnostics.empty());
}
}

TEST_CASE("an empty source lexes to one end of file token")
{
  const auto output = lexed("");
  requireLexemes(output, {{TokenKind::eof, 0, 0}});
  CHECK(output.diagnostics.empty());
}

TEST_CASE("every keyword lexes to its own keyword kind")
{
  const auto keywords =
      std::initializer_list<std::pair<std::string_view, TokenKind>>{
          {"import", TokenKind::keywordImport},
          {"export", TokenKind::keywordExport},
          {"component", TokenKind::keywordComponent},
          {"state", TokenKind::keywordState},
          {"property", TokenKind::keywordProperty},
          {"in", TokenKind::keywordIn},
          {"out", TokenKind::keywordOut},
          {"inout", TokenKind::keywordInout},
          {"private", TokenKind::keywordPrivate},
          {"callback", TokenKind::keywordCallback},
          {"action", TokenKind::keywordAction},
          {"model", TokenKind::keywordModel},
          {"by", TokenKind::keywordBy},
          {"when", TokenKind::keywordWhen},
          {"for", TokenKind::keywordFor},
          {"animate", TokenKind::keywordAnimate},
          {"with", TokenKind::keywordWith},
          {"if", TokenKind::keywordIf},
          {"enter", TokenKind::keywordEnter},
          {"exit", TokenKind::keywordExit},
          {"slot", TokenKind::keywordSlot},
          {"preview", TokenKind::keywordPreview},
          {"test", TokenKind::keywordTest},
          {"true", TokenKind::keywordTrue},
          {"false", TokenKind::keywordFalse},
  };
  for (const auto& [text, kind] : keywords) {
    INFO(std::string{text});
    requireSingleToken(text, kind);
  }
}

TEST_CASE("a word that only contains a keyword is an identifier")
{
  for (const auto text : {"importer", "in_", "Import", "IN", "states", "id",
                          "root", "theme", "onToggled"}) {
    INFO(std::string{text});
    requireSingleToken(text, TokenKind::identifier);
  }
}

TEST_CASE("identifiers take ASCII letters digits and underscores")
{
  requireSingleToken("_", TokenKind::identifier);
  requireSingleToken("a1_B2", TokenKind::identifier);
  requireSingleToken("__private__", TokenKind::identifier);
}

TEST_CASE(
    "a non-ASCII letter ends an identifier and is an unexpected character")
{
  const auto source = std::string{"caf\xC3\xA9"};
  const auto output = lexed(source);
  requireLexemes(output, {{TokenKind::identifier, 0, 3},
                          {TokenKind::error, 3, 2},
                          {TokenKind::eof, 5, 0}});
  requireDiagnostics(output,
                     {{&nacar::syntax_errors::UNEXPECTED_CHARACTER, 3, 2}});
}

TEST_CASE("integers and decimals are separate token kinds")
{
  requireSingleToken("0", TokenKind::integer);
  requireSingleToken("12", TokenKind::integer);
  requireSingleToken("0.5", TokenKind::decimal);
  requireSingleToken("12.0", TokenKind::decimal);
}

TEST_CASE("a decimal point without digits after it is a dot")
{
  requireLexemes(lexed("1."), {{TokenKind::integer, 0, 1},
                               {TokenKind::dot, 1, 1},
                               {TokenKind::eof, 2, 0}});
  requireLexemes(lexed(".5"), {{TokenKind::dot, 0, 1},
                               {TokenKind::integer, 1, 1},
                               {TokenKind::eof, 2, 0}});
}

TEST_CASE("a number glued to letters is one number with unit token")
{
  const auto output = lexed("12px");
  REQUIRE(output.lexemes.size() == 2);
  CHECK(output.lexemes[0].kind == TokenKind::numberWithUnit);
  CHECK(output.lexemes[0].length == 4);
  CHECK(output.lexemes[0].unitLength == 2);
  CHECK(output.diagnostics.empty());
}

TEST_CASE("the unit span of a number with unit is the identifier suffix")
{
  const auto decimal = lexed("0.5s");
  REQUIRE(decimal.lexemes.size() == 2);
  CHECK(decimal.lexemes[0].kind == TokenKind::numberWithUnit);
  CHECK(decimal.lexemes[0].length == 4);
  CHECK(decimal.lexemes[0].unitLength == 1);

  const auto exponent = lexed("1.5e3");
  REQUIRE(exponent.lexemes.size() == 2);
  CHECK(exponent.lexemes[0].kind == TokenKind::numberWithUnit);
  CHECK(exponent.lexemes[0].unitLength == 2);
}

TEST_CASE("a unit may start with an underscore and contain digits")
{
  const auto output = lexed("3_px2");
  REQUIRE(output.lexemes.size() == 2);
  CHECK(output.lexemes[0].kind == TokenKind::numberWithUnit);
  CHECK(output.lexemes[0].unitLength == 4);
}

TEST_CASE("a number followed by a dot and a name is not a unit")
{
  requireLexemes(lexed("12.px"), {{TokenKind::integer, 0, 2},
                                  {TokenKind::dot, 2, 1},
                                  {TokenKind::identifier, 3, 2},
                                  {TokenKind::eof, 5, 0}});
}

TEST_CASE("a string with escaped quotes and backslashes is one string token")
{
  requireSingleToken("\"a\\\"b\\\\c\"", TokenKind::string);
  requireSingleToken("\"\"", TokenKind::string);
}

TEST_CASE("a string may hold any valid UTF-8 text")
{
  requireSingleToken("\"h\xC3\xA9llo \xE2\x82\xAC\"", TokenKind::string);
}

TEST_CASE(
    "an unknown escape is an error token with a diagnostic at the backslash")
{
  const auto output = lexed("\"a\\nb\"");
  requireLexemes(output, {{TokenKind::error, 0, 6}, {TokenKind::eof, 6, 0}});
  requireDiagnostics(output, {{&nacar::syntax_errors::INVALID_ESCAPE, 2, 1}});
}

TEST_CASE("a string reports an unknown escape only once")
{
  const auto output = lexed("\"\\a\\b\\c\"");
  requireLexemes(output, {{TokenKind::error, 0, 8}, {TokenKind::eof, 8, 0}});
  requireDiagnostics(output, {{&nacar::syntax_errors::INVALID_ESCAPE, 1, 1}});
}

TEST_CASE("a string that ends at a line break is an error token ending before "
          "the break")
{
  const auto output = lexed("\"abc\nx");
  requireLexemes(output, {{TokenKind::error, 0, 4},
                          {TokenKind::newline, 4, 1},
                          {TokenKind::identifier, 5, 1},
                          {TokenKind::eof, 6, 0}});
  requireDiagnostics(output,
                     {{&nacar::syntax_errors::UNTERMINATED_STRING, 0, 4}});
}

TEST_CASE("a string that ends at a CRLF line break is unterminated")
{
  const auto output = lexed("\"abc\r\n");
  requireLexemes(output, {{TokenKind::error, 0, 4},
                          {TokenKind::newline, 4, 2},
                          {TokenKind::eof, 6, 0}});
  requireDiagnostics(output,
                     {{&nacar::syntax_errors::UNTERMINATED_STRING, 0, 4}});
}

TEST_CASE("a string that reaches the end of the source is unterminated")
{
  const auto output = lexed("\"abc");
  requireLexemes(output, {{TokenKind::error, 0, 4}, {TokenKind::eof, 4, 0}});
  requireDiagnostics(output,
                     {{&nacar::syntax_errors::UNTERMINATED_STRING, 0, 4}});
}

TEST_CASE("a string with an invalid UTF-8 byte is an error token")
{
  const auto source = bytes({'"', 0xFF, '"'});
  const auto output = lexed(source);
  requireLexemes(output, {{TokenKind::error, 0, 3}, {TokenKind::eof, 3, 0}});
  requireDiagnostics(output, {{&nacar::syntax_errors::INVALID_UTF8, 1, 1}});
}

TEST_CASE("each operator and punctuation mark lexes to its own kind")
{
  const auto marks =
      std::initializer_list<std::pair<std::string_view, TokenKind>>{
          {"<=>", TokenKind::lessEqualGreater},
          {"?", TokenKind::question},
          {":", TokenKind::colon},
          {"==", TokenKind::equalEqual},
          {"!=", TokenKind::bangEqual},
          {"<=", TokenKind::lessEqual},
          {">=", TokenKind::greaterEqual},
          {"&&", TokenKind::ampAmp},
          {"||", TokenKind::pipePipe},
          {"!", TokenKind::bang},
          {"+", TokenKind::plus},
          {"-", TokenKind::minus},
          {"*", TokenKind::star},
          {"/", TokenKind::slash},
          {"<", TokenKind::less},
          {">", TokenKind::greater},
          {"=", TokenKind::equal},
          {".", TokenKind::dot},
          {",", TokenKind::comma},
          {"(", TokenKind::leftParen},
          {")", TokenKind::rightParen},
          {"{", TokenKind::leftBrace},
          {"}", TokenKind::rightBrace},
  };
  for (const auto& [text, kind] : marks) {
    INFO(std::string{text});
    requireSingleToken(text, kind);
  }
}

TEST_CASE("the longest operator wins when operators share a prefix")
{
  requireLexemes(lexed("<=>="), {{TokenKind::lessEqualGreater, 0, 3},
                                 {TokenKind::equal, 3, 1},
                                 {TokenKind::eof, 4, 0}});
  requireLexemes(lexed("<=="), {{TokenKind::lessEqual, 0, 2},
                                {TokenKind::equal, 2, 1},
                                {TokenKind::eof, 3, 0}});
  requireLexemes(lexed("==="), {{TokenKind::equalEqual, 0, 2},
                                {TokenKind::equal, 2, 1},
                                {TokenKind::eof, 3, 0}});
  requireLexemes(lexed("<<"), {{TokenKind::less, 0, 1},
                               {TokenKind::less, 1, 1},
                               {TokenKind::eof, 2, 0}});
}

TEST_CASE("a lone ampersand or pipe is an unexpected character")
{
  requireLexemes(lexed("&"),
                 {{TokenKind::error, 0, 1}, {TokenKind::eof, 1, 0}});
  requireDiagnostics(lexed("&"),
                     {{&nacar::syntax_errors::UNEXPECTED_CHARACTER, 0, 1}});
  requireDiagnostics(lexed("|"),
                     {{&nacar::syntax_errors::UNEXPECTED_CHARACTER, 0, 1}});
}

TEST_CASE("characters outside the grammar are unexpected characters")
{
  for (const auto text :
       {"#", "[", "]", ";", "@", "$", "%", "^", "~", "`", "\\"}) {
    INFO(std::string{text});
    requireDiagnostics(lexed(text),
                       {{&nacar::syntax_errors::UNEXPECTED_CHARACTER, 0, 1}});
  }
  const auto nul = bytes({'a', 0x00, 'b'});
  requireDiagnostics(lexed(nul),
                     {{&nacar::syntax_errors::UNEXPECTED_CHARACTER, 1, 1}});
}

TEST_CASE("a lone carriage return is an unexpected character")
{
  const auto output = lexed("a\rb");
  requireLexemes(output, {{TokenKind::identifier, 0, 1},
                          {TokenKind::error, 1, 1},
                          {TokenKind::identifier, 2, 1},
                          {TokenKind::eof, 3, 0}});
  requireDiagnostics(output,
                     {{&nacar::syntax_errors::UNEXPECTED_CHARACTER, 1, 1}});
}

TEST_CASE("a valid multi-byte character outside a string is one error token")
{
  requireLexemes(lexed("\xE2\x82\xAC"),
                 {{TokenKind::error, 0, 3}, {TokenKind::eof, 3, 0}});
  requireDiagnostics(lexed("\xE2\x82\xAC"),
                     {{&nacar::syntax_errors::UNEXPECTED_CHARACTER, 0, 3}});
}

TEST_CASE("an invalid UTF-8 byte outside a string is a one byte error token")
{
  const auto source = bytes({0x80, 'a'});
  const auto output = lexed(source);
  requireLexemes(output, {{TokenKind::error, 0, 1},
                          {TokenKind::identifier, 1, 1},
                          {TokenKind::eof, 2, 0}});
  requireDiagnostics(output, {{&nacar::syntax_errors::INVALID_UTF8, 0, 1}});
}

TEST_CASE("spaces and tabs form one whitespace trivia token")
{
  requireLexemes(lexed(" \t a"), {{TokenKind::whitespace, 0, 3},
                                  {TokenKind::identifier, 3, 1},
                                  {TokenKind::eof, 4, 0}});
}

TEST_CASE("LF and CRLF are each one newline trivia token")
{
  requireLexemes(lexed("\n\r\n"), {{TokenKind::newline, 0, 1},
                                   {TokenKind::newline, 1, 2},
                                   {TokenKind::eof, 3, 0}});
}

TEST_CASE("a line comment ends before its line break")
{
  requireLexemes(lexed("// hi\r\nx"), {{TokenKind::lineComment, 0, 5},
                                       {TokenKind::newline, 5, 2},
                                       {TokenKind::identifier, 7, 1},
                                       {TokenKind::eof, 8, 0}});
}

TEST_CASE("a line comment at the end of the source needs no line break")
{
  requireSingleToken("//x", TokenKind::lineComment);
}

TEST_CASE("a block comment ends at the first star slash and does not nest")
{
  requireLexemes(lexed("/* a /* b */ x */"), {{TokenKind::blockComment, 0, 12},
                                              {TokenKind::whitespace, 12, 1},
                                              {TokenKind::identifier, 13, 1},
                                              {TokenKind::whitespace, 14, 1},
                                              {TokenKind::star, 15, 1},
                                              {TokenKind::slash, 16, 1},
                                              {TokenKind::eof, 17, 0}});
}

TEST_CASE("an empty block comment is valid")
{
  requireSingleToken("/**/", TokenKind::blockComment);
}

TEST_CASE("a slash star slash does not close its own opener")
{
  const auto output = lexed("/*/");
  requireLexemes(output,
                 {{TokenKind::blockComment, 0, 3}, {TokenKind::eof, 3, 0}});
  requireDiagnostics(output,
                     {{&nacar::syntax_errors::UNTERMINATED_COMMENT, 0, 3}});
}

TEST_CASE("an unterminated block comment runs to the end of the source with a "
          "diagnostic")
{
  const auto output = lexed("/* abc\nx");
  requireLexemes(output,
                 {{TokenKind::blockComment, 0, 8}, {TokenKind::eof, 8, 0}});
  requireDiagnostics(output,
                     {{&nacar::syntax_errors::UNTERMINATED_COMMENT, 0, 8}});
}

TEST_CASE("a block comment with invalid UTF-8 keeps its kind and reports once")
{
  const auto source = bytes({'/', '*', 0xFF, 0xFE, '*', '/'});
  const auto output = lexed(source);
  requireLexemes(output,
                 {{TokenKind::blockComment, 0, 6}, {TokenKind::eof, 6, 0}});
  requireDiagnostics(output, {{&nacar::syntax_errors::INVALID_UTF8, 2, 1}});
}

TEST_CASE("a line comment with invalid UTF-8 keeps its kind and reports once")
{
  const auto source = bytes({'/', '/', 0xFF, 0xFE});
  const auto output = lexed(source);
  requireLexemes(output,
                 {{TokenKind::lineComment, 0, 4}, {TokenKind::eof, 4, 0}});
  requireDiagnostics(output, {{&nacar::syntax_errors::INVALID_UTF8, 2, 1}});
}

TEST_CASE("trailing trivia belongs to the end of file token")
{
  requireLexemes(lexed("x // c"), {{TokenKind::identifier, 0, 1},
                                   {TokenKind::whitespace, 1, 1},
                                   {TokenKind::lineComment, 2, 4},
                                   {TokenKind::eof, 6, 0}});
}

TEST_CASE("a token of exactly the maximum token length is accepted")
{
  const auto source = std::string(nacar::syntax::MAX_TOKEN_BYTES, 'a');
  const auto output = lexed(source);
  requireLexemes(output,
                 {{TokenKind::identifier, 0, nacar::syntax::MAX_TOKEN_BYTES},
                  {TokenKind::eof, nacar::syntax::MAX_TOKEN_BYTES, 0}});
  CHECK(output.diagnostics.empty());
}

TEST_CASE("a token longer than the maximum token length is an error token with "
          "a diagnostic")
{
  const auto length = nacar::syntax::MAX_TOKEN_BYTES + 1;
  const auto source = std::string(length, 'a');
  const auto output = lexed(source);
  requireLexemes(output,
                 {{TokenKind::error, 0, length}, {TokenKind::eof, length, 0}});
  requireDiagnostics(output,
                     {{&nacar::syntax_errors::TOKEN_TOO_LONG, 0, length}});
}

TEST_CASE("a trivia run longer than the maximum token length keeps its kind "
          "and gets a diagnostic")
{
  const auto length = nacar::syntax::MAX_TOKEN_BYTES + 1;
  const auto source = std::string(length, ' ');
  const auto output = lexed(source);
  requireLexemes(output, {{TokenKind::whitespace, 0, length},
                          {TokenKind::eof, length, 0}});
  requireDiagnostics(output,
                     {{&nacar::syntax_errors::TOKEN_TOO_LONG, 0, length}});
}

TEST_CASE("a source larger than the maximum source size is refused")
{
  const auto source = std::string(nacar::syntax::MAX_SOURCE_BYTES + 1, ' ');
  const auto result = nacar::syntax::lex(source);
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::syntax_errors::SOURCE_TOO_LARGE));
}

TEST_CASE("a source of exactly the maximum source size is accepted")
{
  const auto source = std::string(nacar::syntax::MAX_SOURCE_BYTES, ' ');
  const auto result = nacar::syntax::lex(source);
  REQUIRE(result.has_value());
  CHECK(result->lexemes.size() == 2);
}
