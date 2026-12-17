#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/syntax-errors.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <nacar/base/error/error-definition.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::ErrorDefinition;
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
  requireLexemes(output, {{.kind = kind,
                           .begin = 0,
                           .length = static_cast<std::uint32_t>(source.size())},
                          {.kind = TokenKind::eof,
                           .begin = static_cast<std::uint32_t>(source.size()),
                           .length = 0}});
  CHECK(output.diagnostics.empty());
}
}

TEST_CASE("an empty source lexes to one end of file token")
{
  const auto output = lexed("");
  requireLexemes(output, {{.kind = TokenKind::eof, .begin = 0, .length = 0}});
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
  requireLexemes(output,
                 {{.kind = TokenKind::identifier, .begin = 0, .length = 3},
                  {.kind = TokenKind::error, .begin = 3, .length = 2},
                  {.kind = TokenKind::eof, .begin = 5, .length = 0}});
  requireDiagnostics(output,
                     {{.code = &nacar::syntax_errors::UNEXPECTED_CHARACTER,
                       .begin = 3,
                       .length = 2}});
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
  requireLexemes(lexed("1."),
                 {{.kind = TokenKind::integer, .begin = 0, .length = 1},
                  {.kind = TokenKind::dot, .begin = 1, .length = 1},
                  {.kind = TokenKind::eof, .begin = 2, .length = 0}});
  requireLexemes(lexed(".5"),
                 {{.kind = TokenKind::dot, .begin = 0, .length = 1},
                  {.kind = TokenKind::integer, .begin = 1, .length = 1},
                  {.kind = TokenKind::eof, .begin = 2, .length = 0}});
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
  requireLexemes(lexed("12.px"),
                 {{.kind = TokenKind::integer, .begin = 0, .length = 2},
                  {.kind = TokenKind::dot, .begin = 2, .length = 1},
                  {.kind = TokenKind::identifier, .begin = 3, .length = 2},
                  {.kind = TokenKind::eof, .begin = 5, .length = 0}});
}

TEST_CASE("a string with escaped quotes and backslashes is one string token")
{
  requireSingleToken(R"("a\"b\\c")", TokenKind::string);
  requireSingleToken(R"("")", TokenKind::string);
}

TEST_CASE("a string may hold any valid UTF-8 text")
{
  requireSingleToken("\"h\xC3\xA9llo \xE2\x82\xAC\"", TokenKind::string);
}

TEST_CASE(
    "an unknown escape is an error token with a diagnostic at the backslash")
{
  const auto output = lexed(R"("a\nb")");
  requireLexemes(output, {{.kind = TokenKind::error, .begin = 0, .length = 6},
                          {.kind = TokenKind::eof, .begin = 6, .length = 0}});
  requireDiagnostics(output, {{.code = &nacar::syntax_errors::INVALID_ESCAPE,
                               .begin = 2,
                               .length = 1}});
}

TEST_CASE("a string reports an unknown escape only once")
{
  const auto output = lexed(R"("\a\b\c")");
  requireLexemes(output, {{.kind = TokenKind::error, .begin = 0, .length = 8},
                          {.kind = TokenKind::eof, .begin = 8, .length = 0}});
  requireDiagnostics(output, {{.code = &nacar::syntax_errors::INVALID_ESCAPE,
                               .begin = 1,
                               .length = 1}});
}

TEST_CASE("a string that ends at a line break is an error token ending before "
          "the break")
{
  const auto output = lexed("\"abc\nx");
  requireLexemes(output,
                 {{.kind = TokenKind::error, .begin = 0, .length = 4},
                  {.kind = TokenKind::newline, .begin = 4, .length = 1},
                  {.kind = TokenKind::identifier, .begin = 5, .length = 1},
                  {.kind = TokenKind::eof, .begin = 6, .length = 0}});
  requireDiagnostics(output,
                     {{.code = &nacar::syntax_errors::UNTERMINATED_STRING,
                       .begin = 0,
                       .length = 4}});
}

TEST_CASE("a string that ends at a CRLF line break is unterminated")
{
  const auto output = lexed("\"abc\r\n");
  requireLexemes(output, {{.kind = TokenKind::error, .begin = 0, .length = 4},
                          {.kind = TokenKind::newline, .begin = 4, .length = 2},
                          {.kind = TokenKind::eof, .begin = 6, .length = 0}});
  requireDiagnostics(output,
                     {{.code = &nacar::syntax_errors::UNTERMINATED_STRING,
                       .begin = 0,
                       .length = 4}});
}

TEST_CASE("a string that reaches the end of the source is unterminated")
{
  const auto output = lexed("\"abc");
  requireLexemes(output, {{.kind = TokenKind::error, .begin = 0, .length = 4},
                          {.kind = TokenKind::eof, .begin = 4, .length = 0}});
  requireDiagnostics(output,
                     {{.code = &nacar::syntax_errors::UNTERMINATED_STRING,
                       .begin = 0,
                       .length = 4}});
}

TEST_CASE("a string with an invalid UTF-8 byte is an error token")
{
  const auto source = bytes({'"', 0xFF, '"'});
  const auto output = lexed(source);
  requireLexemes(output, {{.kind = TokenKind::error, .begin = 0, .length = 3},
                          {.kind = TokenKind::eof, .begin = 3, .length = 0}});
  requireDiagnostics(output, {{.code = &nacar::syntax_errors::INVALID_UTF8,
                               .begin = 1,
                               .length = 1}});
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
  requireLexemes(lexed("<=>="),
                 {{.kind = TokenKind::lessEqualGreater,
                   .begin = 0,
                   .length = 3},
                  {.kind = TokenKind::equal, .begin = 3, .length = 1},
                  {.kind = TokenKind::eof, .begin = 4, .length = 0}});
  requireLexemes(lexed("<=="),
                 {{.kind = TokenKind::lessEqual, .begin = 0, .length = 2},
                  {.kind = TokenKind::equal, .begin = 2, .length = 1},
                  {.kind = TokenKind::eof, .begin = 3, .length = 0}});
  requireLexemes(lexed("==="),
                 {{.kind = TokenKind::equalEqual, .begin = 0, .length = 2},
                  {.kind = TokenKind::equal, .begin = 2, .length = 1},
                  {.kind = TokenKind::eof, .begin = 3, .length = 0}});
  requireLexemes(lexed("<<"),
                 {{.kind = TokenKind::less, .begin = 0, .length = 1},
                  {.kind = TokenKind::less, .begin = 1, .length = 1},
                  {.kind = TokenKind::eof, .begin = 2, .length = 0}});
}

TEST_CASE("a lone ampersand or pipe is an unexpected character")
{
  requireLexemes(lexed("&"),
                 {{.kind = TokenKind::error, .begin = 0, .length = 1},
                  {.kind = TokenKind::eof, .begin = 1, .length = 0}});
  requireDiagnostics(lexed("&"),
                     {{.code = &nacar::syntax_errors::UNEXPECTED_CHARACTER,
                       .begin = 0,
                       .length = 1}});
  requireDiagnostics(lexed("|"),
                     {{.code = &nacar::syntax_errors::UNEXPECTED_CHARACTER,
                       .begin = 0,
                       .length = 1}});
}

TEST_CASE("characters outside the grammar are unexpected characters")
{
  for (const auto text : {"[", "]", ";", "@", "$", "%", "^", "~", "`", "\\"}) {
    INFO(std::string{text});
    requireDiagnostics(lexed(text),
                       {{.code = &nacar::syntax_errors::UNEXPECTED_CHARACTER,
                         .begin = 0,
                         .length = 1}});
  }
  const auto nul = bytes({'a', 0x00, 'b'});
  requireDiagnostics(lexed(nul),
                     {{.code = &nacar::syntax_errors::UNEXPECTED_CHARACTER,
                       .begin = 1,
                       .length = 1}});
}

TEST_CASE("a lone carriage return is an unexpected character")
{
  const auto output = lexed("a\rb");
  requireLexemes(output,
                 {{.kind = TokenKind::identifier, .begin = 0, .length = 1},
                  {.kind = TokenKind::error, .begin = 1, .length = 1},
                  {.kind = TokenKind::identifier, .begin = 2, .length = 1},
                  {.kind = TokenKind::eof, .begin = 3, .length = 0}});
  requireDiagnostics(output,
                     {{.code = &nacar::syntax_errors::UNEXPECTED_CHARACTER,
                       .begin = 1,
                       .length = 1}});
}

TEST_CASE("a valid multi-byte character outside a string is one error token")
{
  requireLexemes(lexed("\xE2\x82\xAC"),
                 {{.kind = TokenKind::error, .begin = 0, .length = 3},
                  {.kind = TokenKind::eof, .begin = 3, .length = 0}});
  requireDiagnostics(lexed("\xE2\x82\xAC"),
                     {{.code = &nacar::syntax_errors::UNEXPECTED_CHARACTER,
                       .begin = 0,
                       .length = 3}});
}

TEST_CASE("an invalid UTF-8 byte outside a string is a one byte error token")
{
  const auto source = bytes({0x80, 'a'});
  const auto output = lexed(source);
  requireLexemes(output,
                 {{.kind = TokenKind::error, .begin = 0, .length = 1},
                  {.kind = TokenKind::identifier, .begin = 1, .length = 1},
                  {.kind = TokenKind::eof, .begin = 2, .length = 0}});
  requireDiagnostics(output, {{.code = &nacar::syntax_errors::INVALID_UTF8,
                               .begin = 0,
                               .length = 1}});
}

TEST_CASE("spaces and tabs form one whitespace trivia token")
{
  requireLexemes(lexed(" \t a"),
                 {{.kind = TokenKind::whitespace, .begin = 0, .length = 3},
                  {.kind = TokenKind::identifier, .begin = 3, .length = 1},
                  {.kind = TokenKind::eof, .begin = 4, .length = 0}});
}

TEST_CASE("LF and CRLF are each one newline trivia token")
{
  requireLexemes(lexed("\n\r\n"),
                 {{.kind = TokenKind::newline, .begin = 0, .length = 1},
                  {.kind = TokenKind::newline, .begin = 1, .length = 2},
                  {.kind = TokenKind::eof, .begin = 3, .length = 0}});
}

TEST_CASE("a line comment ends before its line break")
{
  requireLexemes(lexed("// hi\r\nx"),
                 {{.kind = TokenKind::lineComment, .begin = 0, .length = 5},
                  {.kind = TokenKind::newline, .begin = 5, .length = 2},
                  {.kind = TokenKind::identifier, .begin = 7, .length = 1},
                  {.kind = TokenKind::eof, .begin = 8, .length = 0}});
}

TEST_CASE("a line comment at the end of the source needs no line break")
{
  requireSingleToken("//x", TokenKind::lineComment);
}

TEST_CASE("a block comment ends at the first star slash and does not nest")
{
  requireLexemes(lexed("/* a /* b */ x */"),
                 {{.kind = TokenKind::blockComment, .begin = 0, .length = 12},
                  {.kind = TokenKind::whitespace, .begin = 12, .length = 1},
                  {.kind = TokenKind::identifier, .begin = 13, .length = 1},
                  {.kind = TokenKind::whitespace, .begin = 14, .length = 1},
                  {.kind = TokenKind::star, .begin = 15, .length = 1},
                  {.kind = TokenKind::slash, .begin = 16, .length = 1},
                  {.kind = TokenKind::eof, .begin = 17, .length = 0}});
}

TEST_CASE("an empty block comment is valid")
{
  requireSingleToken("/**/", TokenKind::blockComment);
}

TEST_CASE("a slash star slash does not close its own opener")
{
  const auto output = lexed("/*/");
  requireLexemes(output,
                 {{.kind = TokenKind::blockComment, .begin = 0, .length = 3},
                  {.kind = TokenKind::eof, .begin = 3, .length = 0}});
  requireDiagnostics(output,
                     {{.code = &nacar::syntax_errors::UNTERMINATED_COMMENT,
                       .begin = 0,
                       .length = 3}});
}

TEST_CASE("an unterminated block comment runs to the end of the source with a "
          "diagnostic")
{
  const auto output = lexed("/* abc\nx");
  requireLexemes(output,
                 {{.kind = TokenKind::blockComment, .begin = 0, .length = 8},
                  {.kind = TokenKind::eof, .begin = 8, .length = 0}});
  requireDiagnostics(output,
                     {{.code = &nacar::syntax_errors::UNTERMINATED_COMMENT,
                       .begin = 0,
                       .length = 8}});
}

TEST_CASE("a block comment with invalid UTF-8 keeps its kind and reports once")
{
  const auto source = bytes({'/', '*', 0xFF, 0xFE, '*', '/'});
  const auto output = lexed(source);
  requireLexemes(output,
                 {{.kind = TokenKind::blockComment, .begin = 0, .length = 6},
                  {.kind = TokenKind::eof, .begin = 6, .length = 0}});
  requireDiagnostics(output, {{.code = &nacar::syntax_errors::INVALID_UTF8,
                               .begin = 2,
                               .length = 1}});
}

TEST_CASE("a line comment with invalid UTF-8 keeps its kind and reports once")
{
  const auto source = bytes({'/', '/', 0xFF, 0xFE});
  const auto output = lexed(source);
  requireLexemes(output,
                 {{.kind = TokenKind::lineComment, .begin = 0, .length = 4},
                  {.kind = TokenKind::eof, .begin = 4, .length = 0}});
  requireDiagnostics(output, {{.code = &nacar::syntax_errors::INVALID_UTF8,
                               .begin = 2,
                               .length = 1}});
}

TEST_CASE("trailing trivia belongs to the end of file token")
{
  requireLexemes(lexed("x // c"),
                 {{.kind = TokenKind::identifier, .begin = 0, .length = 1},
                  {.kind = TokenKind::whitespace, .begin = 1, .length = 1},
                  {.kind = TokenKind::lineComment, .begin = 2, .length = 4},
                  {.kind = TokenKind::eof, .begin = 6, .length = 0}});
}

TEST_CASE("a token of exactly the maximum token length is accepted")
{
  const auto source = std::string(nacar::syntax::MAX_TOKEN_BYTES, 'a');
  const auto output = lexed(source);
  requireLexemes(output, {{.kind = TokenKind::identifier,
                           .begin = 0,
                           .length = nacar::syntax::MAX_TOKEN_BYTES},
                          {.kind = TokenKind::eof,
                           .begin = nacar::syntax::MAX_TOKEN_BYTES,
                           .length = 0}});
  CHECK(output.diagnostics.empty());
}

TEST_CASE("a token longer than the maximum token length is an error token with "
          "a diagnostic")
{
  const auto length = nacar::syntax::MAX_TOKEN_BYTES + 1;
  const auto source = std::string(length, 'a');
  const auto output = lexed(source);
  requireLexemes(output,
                 {{.kind = TokenKind::error, .begin = 0, .length = length},
                  {.kind = TokenKind::eof, .begin = length, .length = 0}});
  requireDiagnostics(output, {{.code = &nacar::syntax_errors::TOKEN_TOO_LONG,
                               .begin = 0,
                               .length = length}});
}

TEST_CASE("a trivia run longer than the maximum token length keeps its kind "
          "and gets a diagnostic")
{
  const auto length = nacar::syntax::MAX_TOKEN_BYTES + 1;
  const auto source = std::string(length, ' ');
  const auto output = lexed(source);
  requireLexemes(output,
                 {{.kind = TokenKind::whitespace, .begin = 0, .length = length},
                  {.kind = TokenKind::eof, .begin = length, .length = 0}});
  requireDiagnostics(output, {{.code = &nacar::syntax_errors::TOKEN_TOO_LONG,
                               .begin = 0,
                               .length = length}});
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

TEST_CASE(
    "a byte-order mark at offset 0 is one trivia lexeme with no diagnostic")
{
  const auto bom = std::string{"\xEF\xBB\xBF", 3};
  const auto source = bom + "a";
  const auto lexed = nacar::syntax::lex(source);
  REQUIRE(lexed.has_value());
  REQUIRE(lexed->lexemes.size() == 3);
  CHECK(lexed->lexemes[0].kind == TokenKind::byteOrderMark);
  CHECK(lexed->lexemes[0].begin == 0);
  CHECK(lexed->lexemes[0].length == 3);
  CHECK(lexed->lexemes[1].kind == TokenKind::identifier);
  CHECK(lexed->lexemes[1].begin == 3);
  CHECK(lexed->diagnostics.empty());
  CHECK(nacar::syntax::isTrivia(TokenKind::byteOrderMark));
}

TEST_CASE("a byte-order mark alone is trivia before the end of file")
{
  const auto source = std::string{"\xEF\xBB\xBF", 3};
  const auto lexed = nacar::syntax::lex(source);
  REQUIRE(lexed.has_value());
  REQUIRE(lexed->lexemes.size() == 2);
  CHECK(lexed->lexemes[0].kind == TokenKind::byteOrderMark);
  CHECK(lexed->lexemes[1].kind == TokenKind::eof);
  CHECK(lexed->lexemes[1].begin == 3);
  CHECK(lexed->diagnostics.empty());
}

TEST_CASE("a byte-order mark after offset 0 is an unexpected character")
{
  const auto source = std::string{"a"} + std::string{"\xEF\xBB\xBF", 3};
  const auto lexed = nacar::syntax::lex(source);
  REQUIRE(lexed.has_value());
  REQUIRE(lexed->lexemes.size() == 3);
  CHECK(lexed->lexemes[0].kind == TokenKind::identifier);
  CHECK(lexed->lexemes[1].kind == TokenKind::error);
  CHECK(lexed->lexemes[1].length == 3);
  REQUIRE(lexed->diagnostics.size() == 1);
  CHECK(lexed->diagnostics[0].code ==
        &nacar::syntax_errors::UNEXPECTED_CHARACTER);
}

TEST_CASE("a second byte-order mark at the start is an unexpected character")
{
  const auto bom = std::string{"\xEF\xBB\xBF", 3};
  const auto lexed = nacar::syntax::lex(bom + bom);
  REQUIRE(lexed.has_value());
  REQUIRE(lexed->lexemes.size() == 3);
  CHECK(lexed->lexemes[0].kind == TokenKind::byteOrderMark);
  CHECK(lexed->lexemes[1].kind == TokenKind::error);
  CHECK(lexed->lexemes[1].begin == 3);
  REQUIRE(lexed->diagnostics.size() == 1);
  CHECK(lexed->diagnostics[0].begin == 3);
}

TEST_CASE("a hash and the letters and digits after it are one colour literal")
{
  const auto output = lexed("#F5F5F7");
  REQUIRE(output.lexemes.size() == 2);
  CHECK(output.lexemes[0].kind == TokenKind::colorLiteral);
  CHECK(output.lexemes[0].begin == 0);
  CHECK(output.lexemes[0].length == 7);
  CHECK(output.lexemes[0].unitLength == 0);
  CHECK(output.diagnostics.empty());
}

TEST_CASE("a colour literal with no characters after the hash is still a "
          "colour literal token, checked later")
{
  const auto output = lexed("#");
  REQUIRE(output.lexemes.size() == 2);
  CHECK(output.lexemes[0].kind == TokenKind::colorLiteral);
  CHECK(output.lexemes[0].length == 1);
  CHECK(output.diagnostics.empty());
}

TEST_CASE("a colour literal ends at the first character that is not a letter, "
          "digit or underscore")
{
  const auto output = lexed("#12-3");
  requireLexemes(output,
                 {{.kind = TokenKind::colorLiteral, .begin = 0, .length = 3},
                  {.kind = TokenKind::minus, .begin = 3, .length = 1},
                  {.kind = TokenKind::integer, .begin = 4, .length = 1},
                  {.kind = TokenKind::eof, .begin = 5, .length = 0}});
  CHECK(output.diagnostics.empty());
}

TEST_CASE("a colour literal may hold letters that are not hexadecimal digits")
{
  const auto output = lexed("#GGxy_9");
  REQUIRE(output.lexemes.size() == 2);
  CHECK(output.lexemes[0].kind == TokenKind::colorLiteral);
  CHECK(output.lexemes[0].length == 7);
  CHECK(output.diagnostics.empty());
}
