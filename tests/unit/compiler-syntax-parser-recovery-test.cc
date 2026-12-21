#include "compiler/syntax/parser.hxx"
#include "compiler/syntax/syntax-errors.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <nacar/base/error/error-definition.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace
{
using nacar::syntax::NodeKind;
using nacar::syntax::ParseOutput;
using nacar::syntax::SyntaxNode;

nacar::syntax::ParseOutput parsed(std::string_view source)
{
  auto output = nacar::syntax::parse(source);
  REQUIRE(output.has_value());
  return std::move(*output);
}

std::size_t countDiagnostics(const ParseOutput& output,
                             const nacar::ErrorDefinition& code)
{
  auto count = std::size_t{0};
  for (const auto& diagnostic : output.diagnostics) {
    if (diagnostic.code == &code) {
      ++count;
    }
  }
  return count;
}

std::string_view kindName(NodeKind kind)
{
  switch (kind) {
    case NodeKind::tokenList:
      return "tokenList";
    case NodeKind::error:
      return "ERROR";
    case NodeKind::file:
      return "file";
    case NodeKind::importDecl:
      return "importDecl";
    case NodeKind::componentDecl:
      return "componentDecl";
    case NodeKind::stateDecl:
      return "stateDecl";
    case NodeKind::componentInstance:
      return "componentInstance";
    case NodeKind::propertyDecl:
      return "propertyDecl";
    case NodeKind::propertyAssignment:
      return "propertyAssignment";
    case NodeKind::idAssignment:
      return "idAssignment";
    case NodeKind::twoWayBinding:
      return "twoWayBinding";
    case NodeKind::callbackDecl:
      return "callbackDecl";
    case NodeKind::actionDecl:
      return "actionDecl";
    case NodeKind::parameter:
      return "parameter";
    case NodeKind::modelDecl:
      return "modelDecl";
    case NodeKind::animateMember:
      return "animateMember";
    case NodeKind::whenBlock:
      return "whenBlock";
    case NodeKind::forBlock:
      return "forBlock";
    case NodeKind::literal:
      return "literal";
    case NodeKind::nameExpr:
      return "nameExpr";
    case NodeKind::memberExpr:
      return "memberExpr";
    case NodeKind::callExpr:
      return "callExpr";
    case NodeKind::unaryExpr:
      return "unaryExpr";
    case NodeKind::binaryExpr:
      return "binaryExpr";
    case NodeKind::parenExpr:
      return "parenExpr";
    case NodeKind::conditionalExpr:
      return "conditionalExpr";
  }
  return "unknown";
}

std::vector<SyntaxNode> childNodes(const SyntaxNode& node)
{
  auto nodes = std::vector<SyntaxNode>{};
  for (const auto& child : node.children()) {
    if (std::holds_alternative<SyntaxNode>(child)) {
      nodes.push_back(std::get<SyntaxNode>(child));
    }
  }
  return nodes;
}

std::string shapeOf(const SyntaxNode& root)
{
  auto out = std::string{};
  auto pending = std::vector<std::variant<SyntaxNode, char>>{root};
  while (!pending.empty()) {
    const auto item = pending.back();
    pending.pop_back();
    if (std::holds_alternative<char>(item)) {
      out += std::get<char>(item);
      continue;
    }
    const auto& node = std::get<SyntaxNode>(item);
    out += kindName(node.kind());
    const auto children = childNodes(node);
    if (children.empty()) {
      continue;
    }
    out += '(';
    pending.emplace_back(')');
    for (auto index = children.size(); index-- > 0;) {
      pending.emplace_back(children[index]);
      if (index > 0) {
        pending.emplace_back(',');
      }
    }
  }
  return out;
}

std::vector<std::string> errorNodeTexts(const SyntaxNode& root)
{
  auto texts = std::vector<std::string>{};
  auto pending = std::vector<SyntaxNode>{root};
  while (!pending.empty()) {
    const auto node = pending.back();
    pending.pop_back();
    if (node.kind() == NodeKind::error) {
      texts.push_back(node.text());
    }
    const auto children = childNodes(node);
    for (auto index = children.size(); index-- > 0;) {
      pending.push_back(children[index]);
    }
  }
  return texts;
}

std::string nestedBlock(std::size_t levels)
{
  auto source = std::string{"component A {\n"};
  for (auto level = std::size_t{0}; level < levels; ++level) {
    source += " Rect {\n";
  }
  for (auto level = std::size_t{0}; level <= levels; ++level) {
    source += "}\n";
  }
  return source;
}

std::string parenthesizedProperty(std::size_t opening, std::size_t closing)
{
  auto source = std::string{"component A {\n  property x: bool = "};
  source += std::string(opening, '(');
  source += '1';
  source += std::string(closing, ')');
  source += "\n}\n";
  return source;
}
}

TEST_CASE("a missing closing brace leaves an empty ERROR node and one "
          "diagnostic at the next declaration")
{
  const auto source = std::string{"component A {\n  property x: bool\n"
                                  "component B {\n  property y: int\n}\n"};
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  CHECK(shapeOf(output.tree.root()) ==
        "file(componentDecl(propertyDecl,ERROR),componentDecl(propertyDecl))");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::UNCLOSED_BLOCK);
  CHECK(output.diagnostics[0].position.line == 3);
  CHECK(output.diagnostics[0].position.column == 1);
}

TEST_CASE("a missing closing brace at the end of the file is one diagnostic")
{
  const auto output = parsed("component A {\n  property x: bool\n");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::UNCLOSED_BLOCK);
  CHECK(output.diagnostics[0].position.line == 3);
  CHECK(output.diagnostics[0].position.column == 1);
}

TEST_CASE("a stray token at file level becomes an ERROR node that holds the "
          "skipped tokens")
{
  const auto source =
      std::string{"component A {\n}\n) junk\ncomponent B {\n}\n"};
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  CHECK(shapeOf(output.tree.root()) ==
        "file(componentDecl,ERROR,componentDecl)");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::UNEXPECTED_TOKEN);
  CHECK(output.diagnostics[0].position.line == 3);
  CHECK(output.diagnostics[0].position.column == 1);
  const auto texts = errorNodeTexts(output.tree.root());
  REQUIRE(texts.size() == 1);
  CHECK(texts[0] == "\n) junk");
}

TEST_CASE("lexer and parser diagnostics together are capped at the limit")
{
  auto source = std::string{};
  for (auto line = std::size_t{0}; line < 150; ++line) {
    source += "@\n";
  }
  source += "component A {\n";
  for (auto line = std::size_t{0}; line < 150; ++line) {
    source += "  width: = 1\n";
  }
  source += "}\n";
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  CHECK(output.diagnostics.size() == nacar::syntax::MAX_PARSE_DIAGNOSTICS);
}

TEST_CASE("true cannot be the name of a property")
{
  const auto output = parsed("component A {\n  property true: bool\n}\n");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::EXPECTED_NAME);
  CHECK(output.diagnostics[0].position.line == 2);
  CHECK(output.diagnostics[0].position.column == 12);
}

TEST_CASE("a member that cannot start a member keeps its tokens in an ERROR "
          "node")
{
  const auto source = std::string{"component A {\n  width 10\n}\n"};
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::UNEXPECTED_TOKEN);
  const auto texts = errorNodeTexts(output.tree.root());
  REQUIRE(texts.size() == 1);
  CHECK(texts[0] == "\n  width 10");
}

TEST_CASE("one bad line in the middle of a 30-line component leaves the other "
          "29 properties as proper nodes")
{
  auto source = std::string{"component A {\n"};
  for (auto line = std::size_t{1}; line <= 29; ++line) {
    if (line == 15) {
      source += "  width: = 10 +\n";
    }
    source += "  property p" + std::to_string(line) +
              ": int = " + std::to_string(line) + "\n";
  }
  source += "}\n";
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code ==
        &nacar::syntax_errors::EXPECTED_EXPRESSION);
  CHECK(output.diagnostics[0].position.line == 16);
  CHECK(output.diagnostics[0].position.column == 10);
  const auto rootChildren = output.tree.root().children();
  REQUIRE(std::holds_alternative<SyntaxNode>(rootChildren[0]));
  const auto& declaration = std::get<SyntaxNode>(rootChildren[0]);
  auto declarations = std::size_t{0};
  auto assignments = std::size_t{0};
  auto errors = std::size_t{0};
  for (const auto& child : declaration.children()) {
    if (!std::holds_alternative<SyntaxNode>(child)) {
      continue;
    }
    const auto& node = std::get<SyntaxNode>(child);
    if (node.kind() == NodeKind::propertyDecl) {
      ++declarations;
    }
    if (node.kind() == NodeKind::propertyAssignment) {
      ++assignments;
    }
    if (node.kind() == NodeKind::error) {
      ++errors;
    }
  }
  CHECK(declarations == 29);
  CHECK(assignments == 1);
  CHECK(errors == 0);
  const auto texts = errorNodeTexts(output.tree.root());
  REQUIRE(texts.size() == 1);
  CHECK(texts[0] == " = 10 +");
}

TEST_CASE("an expression left open before the next property gives one "
          "diagnostic and keeps the next property")
{
  const auto source = std::string{"component A {\n  width: 10 +\n"
                                  "  height: 20\n}\n"};
  const auto output = parsed(source);
  CHECK(shapeOf(output.tree.root()) ==
        "file(componentDecl(propertyAssignment(binaryExpr(literal,ERROR)),"
        "propertyAssignment(literal)))");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code ==
        &nacar::syntax_errors::EXPECTED_EXPRESSION);
  CHECK(output.diagnostics[0].position.line == 3);
  CHECK(output.diagnostics[0].position.column == 3);
}

TEST_CASE("an unterminated expression at the closing brace is one diagnostic")
{
  const auto output = parsed("component A {\n  width: 10 +\n}\n");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code ==
        &nacar::syntax_errors::EXPECTED_EXPRESSION);
  CHECK(output.diagnostics[0].position.line == 3);
  CHECK(output.diagnostics[0].position.column == 1);
}

TEST_CASE("a line with a name and no colon is an unexpected token and an ERROR "
          "node")
{
  const auto output = parsed("component A {\n  width 10\n  height: 20\n}\n");
  CHECK(shapeOf(output.tree.root()) ==
        "file(componentDecl(ERROR,propertyAssignment(literal)))");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::UNEXPECTED_TOKEN);
  CHECK(output.diagnostics[0].position.line == 2);
  CHECK(output.diagnostics[0].position.column == 3);
}

TEST_CASE("a property with a missing colon keeps its type and initializer")
{
  const auto output = parsed("component A {\n  property x bool = 1\n}\n");
  CHECK(shapeOf(output.tree.root()) ==
        "file(componentDecl(propertyDecl(ERROR,literal)))");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::EXPECTED_TOKEN);
  CHECK(output.diagnostics[0].position.line == 2);
  CHECK(output.diagnostics[0].position.column == 14);
}

TEST_CASE("a keyword cannot be the name of a property")
{
  const auto output = parsed("component A {\n  property state: bool\n}\n");
  REQUIRE_FALSE(output.diagnostics.empty());
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::EXPECTED_NAME);
  CHECK(output.diagnostics[0].position.line == 2);
  CHECK(output.diagnostics[0].position.column == 12);
}

TEST_CASE("an id member whose value is a number reports a missing name")
{
  const auto output = parsed("component A {\n  id: 5\n}\n");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::EXPECTED_NAME);
  CHECK(output.diagnostics[0].position.line == 2);
  CHECK(output.diagnostics[0].position.column == 7);
}

TEST_CASE("a call missing its closing parenthesis is one diagnostic at the "
          "closing brace")
{
  const auto output = parsed("component A {\n  width: f(a, b\n}\n");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::EXPECTED_TOKEN);
  CHECK(output.diagnostics[0].position.line == 3);
  CHECK(output.diagnostics[0].position.column == 1);
}

TEST_CASE("a lexer error inside a property gives the lexer diagnostic only")
{
  const auto output = parsed("component A {\n  property x: bool = @\n}\n");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code ==
        &nacar::syntax_errors::UNEXPECTED_CHARACTER);
  CHECK(output.diagnostics[0].position.line == 2);
  CHECK(output.diagnostics[0].position.column == 22);
  CHECK(output.tree.root().text() ==
        "component A {\n  property x: bool = @\n}\n");
}

TEST_CASE("diagnostics of a file are capped at the documented limit")
{
  auto source = std::string{"component A {\n"};
  for (auto line = std::size_t{0}; line < 300; ++line) {
    source += "  width: = 1\n";
  }
  source += "}\n";
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  CHECK(output.diagnostics.size() == nacar::syntax::MAX_PARSE_DIAGNOSTICS);
  CHECK(countDiagnostics(output, nacar::syntax_errors::EXPECTED_EXPRESSION) ==
        nacar::syntax::MAX_PARSE_DIAGNOSTICS);
}

TEST_CASE("lexer diagnostics count toward the same diagnostics cap")
{
  auto source = std::string{};
  source.append(300, '@');
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  CHECK(output.diagnostics.size() == nacar::syntax::MAX_PARSE_DIAGNOSTICS);
  for (const auto& diagnostic : output.diagnostics) {
    CHECK(diagnostic.code == &nacar::syntax_errors::UNEXPECTED_CHARACTER);
  }
}

TEST_CASE("diagnostics are sorted by source offset across lexer and parser")
{
  const auto source = std::string{"component A {\n  width: = 1\n"
                                  "  property x: bool = @\n}\n"};
  const auto output = parsed(source);
  REQUIRE(output.diagnostics.size() == 2);
  CHECK(output.diagnostics[0].begin < output.diagnostics[1].begin);
  CHECK(output.diagnostics[0].code ==
        &nacar::syntax_errors::EXPECTED_EXPRESSION);
  CHECK(output.diagnostics[1].code ==
        &nacar::syntax_errors::UNEXPECTED_CHARACTER);
}

TEST_CASE("CRLF line breaks count as one line break in a diagnostic position")
{
  const auto output =
      parsed("component A {\r\n  width: 10 +\r\n  height: 20\r\n}\r\n");
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].position.line == 3);
  CHECK(output.diagnostics[0].position.column == 3);
}

TEST_CASE(
    "100000 opening parentheses in a property give one nesting diagnostic "
    "and keep the tree lossless")
{
  const auto source = parenthesizedProperty(100000, 0);
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  CHECK(countDiagnostics(output, nacar::syntax_errors::NESTING_TOO_DEEP) == 1);
  CHECK(output.diagnostics.size() <= 2);
}

TEST_CASE("100000 opening parentheses at file level give one diagnostic")
{
  const auto source = std::string(100000, '(');
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::UNEXPECTED_TOKEN);
}

TEST_CASE("the nesting limit counts the component body and the initializer, "
          "so 94 nested parentheses are accepted and 95 are refused")
{
  const auto accepted = parsed(parenthesizedProperty(94, 94));
  CHECK(accepted.diagnostics.empty());
  const auto refused = parsed(parenthesizedProperty(95, 95));
  CHECK(countDiagnostics(refused, nacar::syntax_errors::NESTING_TOO_DEEP) == 1);
  CHECK(refused.diagnostics.size() == 1);
  CHECK(refused.tree.root().text() == parenthesizedProperty(95, 95));
}

TEST_CASE("96 nested component bodies are accepted and 97 are refused")
{
  const auto accepted = parsed(nestedBlock(95));
  CHECK(accepted.diagnostics.empty());
  const auto refused = parsed(nestedBlock(96));
  CHECK(countDiagnostics(refused, nacar::syntax_errors::NESTING_TOO_DEEP) == 1);
  CHECK(refused.tree.root().text() == nestedBlock(96));
}

TEST_CASE("100000 unary operators give one nesting diagnostic and keep the "
          "tree lossless")
{
  auto source = std::string{"component A {\n  property x: bool = "};
  source += std::string(100000, '!');
  source += "true\n}\n";
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  CHECK(countDiagnostics(output, nacar::syntax_errors::NESTING_TOO_DEEP) == 1);
}

TEST_CASE("a binary chain of 100000 terms gives one nesting diagnostic and "
          "keeps the tree lossless")
{
  auto source = std::string{"component A {\n  property x: int = 1"};
  for (auto term = std::size_t{0}; term < 100000; ++term) {
    source += " + 1";
  }
  source += "\n}\n";
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  CHECK(countDiagnostics(output, nacar::syntax_errors::NESTING_TOO_DEEP) == 1);
}

TEST_CASE("a UTF-8 byte-order mark at offset 0 is leading trivia and parses "
          "with no diagnostic")
{
  const auto source = std::string{"\xEF\xBB\xBF", 3} +
                      std::string{"component A {\n  property x: bool\n}\n"};
  const auto output = parsed(source);
  CHECK(output.diagnostics.empty());
  CHECK(output.tree.root().text() == source);
  const auto rootChildren = output.tree.root().children();
  const auto& component = std::get<SyntaxNode>(rootChildren[0]);
  const auto componentChildren = component.children();
  const auto& keyword =
      std::get<nacar::syntax::SyntaxToken>(componentChildren[0]);
  REQUIRE(keyword.leadingTrivia().size() == 1);
  CHECK(keyword.leadingTrivia()[0].kind ==
        nacar::syntax::TokenKind::byteOrderMark);
}

TEST_CASE("a byte-order mark after offset 0 is one unexpected character with "
          "one diagnostic")
{
  const auto source =
      std::string{"component A {\n}\n"} + std::string{"\xEF\xBB\xBF", 3};
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code ==
        &nacar::syntax_errors::UNEXPECTED_CHARACTER);
  CHECK(output.diagnostics[0].begin == 16);
}

TEST_CASE("an empty source keeps no diagnostic and a lossless empty file")
{
  const auto output = parsed("");
  CHECK(output.diagnostics.empty());
  CHECK(output.tree.root().text().empty());
  CHECK(output.tree.root().kind() == NodeKind::file);
}

TEST_CASE(
    "a block skipped after the nesting limit ends at its own closing brace")
{
  auto source = std::string{"component A {\n"};
  for (auto level = std::size_t{0}; level < 96; ++level) {
    source += " Rect {\n";
  }
  source += "  Inner {\n   Deep {\n   }\n  }\n";
  for (auto level = std::size_t{0}; level < 97; ++level) {
    source += "}\n";
  }
  source += "component B {\n  property y: int\n}\n";
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code == &nacar::syntax_errors::NESTING_TOO_DEEP);
  CHECK(output.diagnostics[0].position.line == 98);
  CHECK(output.diagnostics[0].position.column == 3);
  const auto rootChildren = output.tree.root().children();
  auto components = std::size_t{0};
  for (const auto& child : rootChildren) {
    if (std::holds_alternative<SyntaxNode>(child) &&
        std::get<SyntaxNode>(child).kind() == NodeKind::componentDecl) {
      ++components;
    }
  }
  CHECK(components == 2);
}

TEST_CASE("a long binary chain releases its nesting levels for later members")
{
  auto chain = std::string{"1"};
  for (auto operand = 0; operand < 90; ++operand) {
    chain += " + 1";
  }
  const auto parens = std::string(90, '(') + "1" + std::string(90, ')');
  const auto source = "component A {\n  property x: int = " + chain +
                      "\n  property y: bool = " + parens +
                      "\n}\ncomponent B {\n  property z: bool = " + parens +
                      "\n}\n";
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  CHECK(output.diagnostics.empty());
}

TEST_CASE("an expression error before a comma stops at the comma so the next "
          "argument parses")
{
  const auto source = std::string{"component A {\n  x: f(a + , c)\n}\n"};
  const auto output = parsed(source);
  CHECK(output.tree.root().text() == source);
  REQUIRE(output.diagnostics.size() == 1);
  CHECK(output.diagnostics[0].code ==
        &nacar::syntax_errors::EXPECTED_EXPRESSION);
  CHECK(std::size_t{output.diagnostics[0].begin} == source.find(','));
  CHECK(output.diagnostics[0].length == 1);
  CHECK(output.diagnostics[0].position.line == 2);
  CHECK(output.diagnostics[0].position.column == 12);
  CHECK(shapeOf(output.tree.root()) ==
        "file(componentDecl(propertyAssignment(callExpr(nameExpr,"
        "binaryExpr(nameExpr,ERROR),nameExpr))))");
}
