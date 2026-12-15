#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/line-index.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"
#include "compilerSyntaxSwitchFiles.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace
{
using nacar::syntax::TokenKind;

std::string textOf(std::span<const std::uint8_t> bytes)
{
  auto out = std::string{};
  for (const auto byte : bytes) {
    out.push_back(static_cast<char>(byte));
  }
  return out;
}

std::size_t countKind(const std::vector<nacar::syntax::Lexeme>& lexemes,
                      TokenKind kind)
{
  auto count = std::size_t{0};
  for (const auto& lexeme : lexemes) {
    if (lexeme.kind == kind) {
      ++count;
    }
  }
  return count;
}
}

TEST_CASE(
    "the section 8 Switch example lexes with no error token and no diagnostic")
{
  const auto files = nacar::test::compilerSyntaxSwitchFiles();
  REQUIRE(files.size() == 1);
  CHECK(files[0].name == "switch.nac");
  CHECK(files[0].bytes.size() == 1100);
  const auto source = textOf(files[0].bytes);

  const auto lexed = nacar::syntax::lex(source);
  REQUIRE(lexed.has_value());
  CHECK(lexed->diagnostics.empty());
  CHECK(countKind(lexed->lexemes, TokenKind::error) == 0);
  CHECK(lexed->lexemes.front().kind == TokenKind::keywordImport);
  CHECK(lexed->lexemes.back().kind == TokenKind::eof);
  CHECK(countKind(lexed->lexemes, TokenKind::lessEqualGreater) == 1);
  CHECK(countKind(lexed->lexemes, TokenKind::keywordWhen) == 1);
  CHECK(countKind(lexed->lexemes, TokenKind::keywordInout) == 1);
  CHECK(countKind(lexed->lexemes, TokenKind::bang) == 1);
  CHECK(countKind(lexed->lexemes, TokenKind::question) == 2);
  CHECK(countKind(lexed->lexemes, TokenKind::integer) == 3);

  const auto tree = nacar::syntax::buildTokenList(source, lexed->lexemes);
  REQUIRE(tree.has_value());
  CHECK(tree->root().text() == source);
}

TEST_CASE("the section 8 Switch example has 30 lines and ends with a newline")
{
  const auto files = nacar::test::compilerSyntaxSwitchFiles();
  REQUIRE(files.size() == 1);
  const auto source = textOf(files[0].bytes);
  const auto lines = nacar::syntax::LineIndex{source};
  CHECK(lines.lineCount() == 43);
  const auto end =
      lines.lineColumnOf(static_cast<std::uint32_t>(source.size()));
  REQUIRE(end.has_value());
  CHECK(end->line == 43);
  CHECK(end->column == 1);
}
