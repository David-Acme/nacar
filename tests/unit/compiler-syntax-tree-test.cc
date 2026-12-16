#include "compiler/syntax/green.hxx"
#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/syntax-errors.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <nacar/base/error/error-definition.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace
{
using nacar::syntax::GreenTrivia;
using nacar::syntax::Lexeme;
using nacar::syntax::NodeKind;
using nacar::syntax::SyntaxElement;
using nacar::syntax::SyntaxNode;
using nacar::syntax::SyntaxToken;
using nacar::syntax::SyntaxTree;
using nacar::syntax::TokenKind;
using nacar::syntax::TokenParams;
using nacar::syntax::TreeBuilder;

SyntaxTree treeOf(std::string_view source)
{
  auto lexed = nacar::syntax::lex(source);
  REQUIRE(lexed.has_value());
  auto tree = nacar::syntax::buildTokenList(source, lexed->lexemes);
  REQUIRE(tree.has_value());
  return std::move(*tree);
}

SyntaxToken tokenAt(const SyntaxNode& node, std::size_t index)
{
  const auto children = node.children();
  REQUIRE(index < children.size());
  const auto* token = std::get_if<SyntaxToken>(&children[index]);
  REQUIRE(token != nullptr);
  return *token;
}

SyntaxNode nodeAt(const SyntaxNode& node, std::size_t index)
{
  const auto children = node.children();
  REQUIRE(index < children.size());
  const auto* child = std::get_if<SyntaxNode>(&children[index]);
  REQUIRE(child != nullptr);
  return *child;
}

TokenParams identifier(std::string text)
{
  return TokenParams{.kind = TokenKind::identifier,
                     .text = std::move(text),
                     .leadingTrivia = {},
                     .unitLength = 0};
}
}

TEST_CASE("a token list built from lexer output reproduces the source bytes")
{
  const auto source = std::string{"x // c\ny\n"};
  const auto tree = treeOf(source);
  CHECK(tree.root().kind() == NodeKind::tokenList);
  CHECK(tree.root().text() == source);
  CHECK(tree.root().offset() == 0);
  CHECK(tree.root().length() == source.size());
}

TEST_CASE("the tree of an empty source holds one end of file token")
{
  const auto tree = treeOf("");
  REQUIRE(tree.root().children().size() == 1);
  const auto eof = tokenAt(tree.root(), 0);
  CHECK(eof.kind() == TokenKind::eof);
  CHECK(eof.length() == 0);
  CHECK(tree.root().text().empty());
}

TEST_CASE("a token owns the trivia that precedes it")
{
  const auto tree = treeOf("x // c\ny");
  REQUIRE(tree.root().children().size() == 3);
  const auto y = tokenAt(tree.root(), 1);
  CHECK(y.kind() == TokenKind::identifier);
  CHECK(y.text() == "y");
  CHECK(y.offset() == 1);
  CHECK(y.textOffset() == 7);
  CHECK(y.textLength() == 1);
  CHECK(y.length() == 7);
  REQUIRE(y.leadingTrivia().size() == 3);
  CHECK(y.leadingTrivia()[0].kind == TokenKind::whitespace);
  CHECK(y.leadingTrivia()[1].kind == TokenKind::lineComment);
  CHECK(y.leadingTrivia()[1].text == "// c");
  CHECK(y.leadingTrivia()[2].kind == TokenKind::newline);
  CHECK(y.fullText() == " // c\ny");
}

TEST_CASE("the end of file token carries the trailing trivia")
{
  const auto tree = treeOf("x // c");
  REQUIRE(tree.root().children().size() == 2);
  const auto eof = tokenAt(tree.root(), 1);
  CHECK(eof.kind() == TokenKind::eof);
  CHECK(eof.offset() == 1);
  CHECK(eof.length() == 5);
  CHECK(eof.textOffset() == 6);
  CHECK(eof.textLength() == 0);
}

TEST_CASE("a token keeps the unit length of a number with unit")
{
  const auto tree = treeOf("12px");
  const auto number = tokenAt(tree.root(), 0);
  CHECK(number.kind() == TokenKind::numberWithUnit);
  CHECK(number.text() == "12px");
  CHECK(number.unitLength() == 2);
}

TEST_CASE("a red node knows its parent and a root has no parent")
{
  const auto tree = treeOf("x");
  CHECK_FALSE(tree.root().parent().has_value());
  const auto x = tokenAt(tree.root(), 0);
  const auto parent = x.parent();
  CHECK(parent.has_value());
  if (parent) {
    CHECK(parent->kind() == NodeKind::tokenList);
    CHECK(parent->offset() == 0);
  }
}

TEST_CASE("a child node reports its absolute offset from its parent's position")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("a"));
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("b"));
  builder.finishNode();
  builder.finishNode();
  auto tree = builder.finish();
  REQUIRE(tree.has_value());
  const auto inner = nodeAt(tree->root(), 1);
  CHECK(inner.offset() == 1);
  CHECK(inner.length() == 1);
  CHECK(inner.text() == "b");
  const auto back = inner.parent();
  CHECK(back.has_value());
  if (back) {
    CHECK(back->green() == tree->root().green());
  }
}

TEST_CASE("identical tokens are interned to one green token")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("a"));
  builder.token(identifier("a"));
  builder.token(identifier("b"));
  builder.finishNode();
  auto tree = builder.finish();
  REQUIRE(tree.has_value());
  const auto first = tokenAt(tree->root(), 0);
  const auto second = tokenAt(tree->root(), 1);
  const auto third = tokenAt(tree->root(), 2);
  CHECK(first.green() == second.green());
  CHECK(first.green() != third.green());
  CHECK(first.offset() == 0);
  CHECK(second.offset() == 1);
}

TEST_CASE(
    "identical subtrees are interned to one green node at different offsets")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("a"));
  builder.finishNode();
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("a"));
  builder.finishNode();
  builder.finishNode();
  auto tree = builder.finish();
  REQUIRE(tree.has_value());
  const auto left = nodeAt(tree->root(), 0);
  const auto right = nodeAt(tree->root(), 1);
  CHECK(left.green() == right.green());
  CHECK(left.offset() == 0);
  CHECK(right.offset() == 1);
}

TEST_CASE("the same text with different trivia is a different green token")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("a"));
  builder.token(
      TokenParams{.kind = TokenKind::identifier,
                  .text = "a",
                  .leadingTrivia = {GreenTrivia{.kind = TokenKind::whitespace,
                                                .text = " "}},
                  .unitLength = 0});
  builder.finishNode();
  auto tree = builder.finish();
  REQUIRE(tree.has_value());
  CHECK(tokenAt(tree->root(), 0).green() != tokenAt(tree->root(), 1).green());
  CHECK(tree->root().text() == "a a");
}

TEST_CASE("a builder with a finished root and no open node succeeds")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("a"));
  builder.finishNode();
  const auto tree = builder.finish();
  REQUIRE(tree.has_value());
  CHECK(tree->root().text() == "a");
}

TEST_CASE("a builder with a token outside any node fails")
{
  auto builder = TreeBuilder{};
  builder.token(identifier("a"));
  builder.startNode(NodeKind::tokenList);
  builder.finishNode();
  const auto tree = builder.finish();
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::UNBALANCED_BUILDER));
}

TEST_CASE("a builder that finishes a node it never opened fails")
{
  auto builder = TreeBuilder{};
  builder.finishNode();
  const auto tree = builder.finish();
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::UNBALANCED_BUILDER));
}

TEST_CASE("a builder with a node left open fails")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("a"));
  const auto tree = builder.finish();
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::UNBALANCED_BUILDER));
}

TEST_CASE("a builder with two root nodes fails")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  builder.finishNode();
  builder.startNode(NodeKind::tokenList);
  builder.finishNode();
  const auto tree = builder.finish();
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::UNBALANCED_BUILDER));
}

TEST_CASE("a builder with no node at all fails")
{
  auto builder = TreeBuilder{};
  const auto tree = builder.finish();
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::UNBALANCED_BUILDER));
}

TEST_CASE("lexemes that leave a gap do not reproduce the source")
{
  const auto lexemes = std::vector<Lexeme>{
      Lexeme{.kind = TokenKind::eof, .begin = 0, .length = 0, .unitLength = 0}};
  const auto tree = nacar::syntax::buildTokenList("ab", lexemes);
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::LEXEME_MISMATCH));
}

TEST_CASE("a lexeme that starts outside the source is refused")
{
  const auto lexemes = std::vector<Lexeme>{Lexeme{.kind = TokenKind::identifier,
                                                  .begin = 5,
                                                  .length = 1,
                                                  .unitLength = 0}};
  const auto tree = nacar::syntax::buildTokenList("ab", lexemes);
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE("a lexeme that runs past the end of the source is refused")
{
  const auto lexemes = std::vector<Lexeme>{Lexeme{.kind = TokenKind::identifier,
                                                  .begin = 1,
                                                  .length = 2,
                                                  .unitLength = 0}};
  const auto tree = nacar::syntax::buildTokenList("ab", lexemes);
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE(
    "the token list built from the lexer keeps the lexer lexemes in order")
{
  const auto source = std::string{"a b"};
  const auto lexed = nacar::syntax::lex(source);
  REQUIRE(lexed.has_value());
  const auto tree = nacar::syntax::buildTokenList(source, lexed->lexemes);
  REQUIRE(tree.has_value());
  const auto children = tree->root().children();
  REQUIRE(children.size() == 3);
  CHECK(tokenAt(tree->root(), 0).text() == "a");
  CHECK(tokenAt(tree->root(), 1).text() == "b");
  CHECK(tokenAt(tree->root(), 2).kind() == TokenKind::eof);
}

TEST_CASE("a checkpoint lets a node wrap the children added after it")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("a"));
  const auto position = builder.checkpoint();
  CHECK(position == 1);
  builder.token(identifier("b"));
  builder.startNodeAt(position, NodeKind::binaryExpr);
  builder.token(identifier("c"));
  builder.finishNode();
  builder.finishNode();
  const auto tree = builder.finish();
  REQUIRE(tree.has_value());
  CHECK(tree->root().text() == "abc");
  const auto children = tree->root().children();
  REQUIRE(children.size() == 2);
  REQUIRE(std::holds_alternative<SyntaxNode>(children[1]));
  const auto& wrapped = std::get<SyntaxNode>(children[1]);
  CHECK(wrapped.kind() == NodeKind::binaryExpr);
  CHECK(wrapped.text() == "bc");
}

TEST_CASE("a checkpoint can wrap an earlier node to make left-nested trees")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  const auto position = builder.checkpoint();
  builder.token(identifier("a"));
  builder.startNodeAt(position, NodeKind::binaryExpr);
  builder.token(identifier("b"));
  builder.finishNode();
  const auto wrapping = builder.checkpoint();
  CHECK(wrapping == 1);
  builder.startNodeAt(position, NodeKind::binaryExpr);
  builder.token(identifier("c"));
  builder.finishNode();
  builder.finishNode();
  const auto tree = builder.finish();
  REQUIRE(tree.has_value());
  CHECK(tree->root().text() == "abc");
  const auto children = tree->root().children();
  REQUIRE(children.size() == 1);
  const auto& outer = std::get<SyntaxNode>(children[0]);
  CHECK(outer.kind() == NodeKind::binaryExpr);
  const auto outerChildren = outer.children();
  REQUIRE(outerChildren.size() == 2);
  CHECK(std::get<SyntaxNode>(outerChildren[0]).kind() == NodeKind::binaryExpr);
}

TEST_CASE("a checkpoint past the open node's children fails at finish")
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  builder.token(identifier("a"));
  builder.startNodeAt(5, NodeKind::binaryExpr);
  builder.finishNode();
  builder.finishNode();
  const auto tree = builder.finish();
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::UNBALANCED_BUILDER));
}

TEST_CASE("a checkpoint wrap with no open node fails at finish")
{
  auto builder = TreeBuilder{};
  builder.startNodeAt(0, NodeKind::binaryExpr);
  builder.finishNode();
  const auto tree = builder.finish();
  REQUIRE_FALSE(tree.has_value());
  CHECK(nacar::is(tree.error(), nacar::syntax_errors::UNBALANCED_BUILDER));
}
