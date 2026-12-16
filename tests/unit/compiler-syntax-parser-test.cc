#include "compiler/syntax/parser.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"
#include "compilerSyntaxSwitchFiles.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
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

ParseOutput parsed(std::string_view source)
{
  auto output = nacar::syntax::parse(source);
  REQUIRE(output.has_value());
  return std::move(*output);
}

std::string shapeOfSource(std::string_view source)
{
  auto output = parsed(source);
  REQUIRE(output.diagnostics.empty());
  REQUIRE(output.tree.root().text() == source);
  return shapeOf(output.tree.root());
}

std::string componentShapeOf(std::string_view source)
{
  auto output = parsed(source);
  REQUIRE(output.diagnostics.empty());
  REQUIRE(output.tree.root().text() == source);
  const auto children = output.tree.root().children();
  auto components = std::vector<std::string>{};
  for (const auto& child : children) {
    if (std::holds_alternative<SyntaxNode>(child)) {
      components.push_back(shapeOf(std::get<SyntaxNode>(child)));
    }
  }
  REQUIRE(components.size() == 1);
  return components.front();
}

std::string bodyShape(std::string_view member)
{
  auto source = std::string{"component A {\n"};
  source += member;
  source += "\n}\n";
  return componentShapeOf(source);
}

std::string expressionShape(std::string_view expression)
{
  auto source = std::string{"component A {\n  x: "};
  source += expression;
  source += "\n}\n";
  return componentShapeOf(source);
}

std::string componentShape(std::string_view member)
{
  return bodyShape(member);
}
}

TEST_CASE("an empty source is an empty file with no diagnostics")
{
  CHECK(shapeOfSource("") == "file");
}

TEST_CASE("an import declaration holds a dotted path and a name list")
{
  CHECK(shapeOfSource("import nacar.behaviors { Toggle, Rect, }\n") ==
        "file(importDecl)");
}

TEST_CASE("an exported component and a state block are declarations")
{
  CHECK(shapeOfSource("export component A {}\nstate B {}\n") ==
        "file(componentDecl,stateDecl)");
}

TEST_CASE("a state block holds property declarations like a component")
{
  CHECK(
      shapeOfSource("state App {\n  property theme: string = \"dark\"\n}\n") ==
      "file(stateDecl(propertyDecl(literal)))");
}

TEST_CASE("every property qualifier makes a property declaration")
{
  CHECK(componentShape("  in property a: bool = true\n"
                       "  out property b: int\n"
                       "  inout property c: string\n"
                       "  private property d: bool = false\n"
                       "  property e: instant") ==
        "componentDecl(propertyDecl(literal),propertyDecl,propertyDecl,"
        "propertyDecl(literal),propertyDecl)");
}

TEST_CASE("an id, a property assignment, a two-way binding and a child are "
          "distinct members")
{
  CHECK(componentShape("  id: root1\n"
                       "  width: 10dp\n"
                       "  checked <=> root.checked\n"
                       "  Rect {\n"
                       "  }") ==
        "componentDecl(idAssignment,propertyAssignment(literal),"
        "twoWayBinding,componentInstance)");
}

TEST_CASE("callback and action declarations keep their parameters")
{
  CHECK(componentShape("  callback toggled(checked: bool, count: int)\n"
                       "  action save()") ==
        "componentDecl(callbackDecl(parameter,parameter),actionDecl)");
}

TEST_CASE("a model, an animate member, a when block and a for block")
{
  CHECK(componentShape("  model items: Item by store\n"
                       "  animate color with theme.motion.fast\n"
                       "  when !root.enabled {\n"
                       "    opacity: 1\n"
                       "  }\n"
                       "  for item in items {\n"
                       "    label: item\n"
                       "  }") ==
        "componentDecl(modelDecl,animateMember(memberExpr),"
        "whenBlock(unaryExpr(memberExpr),propertyAssignment(literal)),"
        "forBlock(propertyAssignment(nameExpr)))");
}

TEST_CASE(
    "a literal with a unit, a string, a boolean and a number are literals")
{
  CHECK(expressionShape("12dp") ==
        "componentDecl(propertyAssignment(literal))");
  CHECK(expressionShape("\"text\"") ==
        "componentDecl(propertyAssignment(literal))");
  CHECK(expressionShape("true") ==
        "componentDecl(propertyAssignment(literal))");
  CHECK(expressionShape("0") == "componentDecl(propertyAssignment(literal))");
}

TEST_CASE("a bare name is a name expression and a dotted path a member access")
{
  CHECK(expressionShape("a") == "componentDecl(propertyAssignment(nameExpr))");
  CHECK(expressionShape("a.b.c") ==
        "componentDecl(propertyAssignment(memberExpr))");
}

TEST_CASE(
    "a call takes a path callee, arguments and an optional trailing comma")
{
  CHECK(expressionShape("f(a, b,)") ==
        "componentDecl(propertyAssignment(callExpr(nameExpr,nameExpr,nameExpr))"
        ")");
  CHECK(expressionShape("root.toggled(root.checked)") ==
        "componentDecl(propertyAssignment(callExpr(memberExpr,memberExpr)))");
  CHECK(expressionShape("f()") ==
        "componentDecl(propertyAssignment(callExpr(nameExpr)))");
}

TEST_CASE("unary operators and parentheses are their own nodes")
{
  CHECK(expressionShape("!a") ==
        "componentDecl(propertyAssignment(unaryExpr(nameExpr)))");
  CHECK(expressionShape("-(a)") ==
        "componentDecl(propertyAssignment(unaryExpr(parenExpr(nameExpr))))");
  CHECK(expressionShape("(a)") ==
        "componentDecl(propertyAssignment(parenExpr(nameExpr)))");
}

TEST_CASE("a binary operator with one operand is not wrapped")
{
  CHECK(expressionShape("a") == "componentDecl(propertyAssignment(nameExpr))");
}

TEST_CASE("binary operators are left associative")
{
  CHECK(expressionShape("a - b - c") ==
        "componentDecl(propertyAssignment(binaryExpr(binaryExpr(nameExpr,"
        "nameExpr),nameExpr)))");
  CHECK(expressionShape("a / b * c") ==
        "componentDecl(propertyAssignment(binaryExpr(binaryExpr(nameExpr,"
        "nameExpr),nameExpr)))");
}

TEST_CASE("multiplication binds tighter than addition")
{
  CHECK(expressionShape("a + b * c") ==
        "componentDecl(propertyAssignment(binaryExpr(nameExpr,"
        "binaryExpr(nameExpr,nameExpr))))");
  CHECK(expressionShape("a * b + c") ==
        "componentDecl(propertyAssignment(binaryExpr(binaryExpr(nameExpr,"
        "nameExpr),nameExpr)))");
}

TEST_CASE("logical and binds tighter than logical or")
{
  CHECK(expressionShape("a || b && c") ==
        "componentDecl(propertyAssignment(binaryExpr(nameExpr,"
        "binaryExpr(nameExpr,nameExpr))))");
}

TEST_CASE("relational binds tighter than equality")
{
  CHECK(expressionShape("a == b < c") ==
        "componentDecl(propertyAssignment(binaryExpr(nameExpr,"
        "binaryExpr(nameExpr,nameExpr))))");
  CHECK(expressionShape("a != b >= c") ==
        "componentDecl(propertyAssignment(binaryExpr(nameExpr,"
        "binaryExpr(nameExpr,nameExpr))))");
}

TEST_CASE("unary binds tighter than multiplication")
{
  CHECK(expressionShape("-a * b") ==
        "componentDecl(propertyAssignment(binaryExpr(unaryExpr(nameExpr),"
        "nameExpr)))");
}

TEST_CASE("a conditional expression is a node over its three parts")
{
  CHECK(expressionShape("a ? b : c") ==
        "componentDecl(propertyAssignment(conditionalExpr(nameExpr,nameExpr,"
        "nameExpr)))");
  CHECK(expressionShape("a + b ? c : d") ==
        "componentDecl(propertyAssignment(conditionalExpr(binaryExpr(nameExpr,"
        "nameExpr),nameExpr,nameExpr)))");
}

TEST_CASE("a conditional expression is right associative")
{
  CHECK(expressionShape("a ? b : c ? d : e") ==
        "componentDecl(propertyAssignment(conditionalExpr(nameExpr,nameExpr,"
        "conditionalExpr(nameExpr,nameExpr,nameExpr))))");
}

TEST_CASE("the section 8 Switch example parses with no diagnostic and keeps "
          "every byte")
{
  const auto files = nacar::test::compilerSyntaxSwitchFiles();
  REQUIRE(files.size() == 1);
  auto source = std::string{};
  for (const auto byte : files[0].bytes) {
    source.push_back(static_cast<char>(byte));
  }
  const auto output = parsed(source);
  CHECK(output.diagnostics.empty());
  CHECK(output.tree.root().text() == source);
  CHECK(shapeOf(output.tree.root())
            .starts_with("file(importDecl,componentDecl("));
}

TEST_CASE("a binding that names a keyword is a diagnostic, not a name")
{
  const auto output = parsed("component A {\n  x: if\n}\n");
  REQUIRE_FALSE(output.diagnostics.empty());
  CHECK(output.tree.root().text() == "component A {\n  x: if\n}\n");
}

TEST_CASE(
    "every pair of binary operators at different levels nests by precedence")
{
  struct Operator
  {
    std::string_view text;
    std::size_t level;
  };
  constexpr auto OPERATORS = std::to_array<Operator>({
      {.text = "||", .level = 0},
      {.text = "&&", .level = 1},
      {.text = "==", .level = 2},
      {.text = "!=", .level = 2},
      {.text = "<", .level = 3},
      {.text = "<=", .level = 3},
      {.text = ">", .level = 3},
      {.text = ">=", .level = 3},
      {.text = "+", .level = 4},
      {.text = "-", .level = 4},
      {.text = "*", .level = 5},
      {.text = "/", .level = 5},
  });
  for (const auto& low : OPERATORS) {
    for (const auto& high : OPERATORS) {
      if (low.level >= high.level) {
        continue;
      }
      CHECK(expressionShape("a " + std::string{low.text} + " b " +
                            std::string{high.text} + " c") ==
            "componentDecl(propertyAssignment(binaryExpr(nameExpr,"
            "binaryExpr(nameExpr,nameExpr))))");
      CHECK(expressionShape("a " + std::string{high.text} + " b " +
                            std::string{low.text} + " c") ==
            "componentDecl(propertyAssignment(binaryExpr(binaryExpr(nameExpr,"
            "nameExpr),nameExpr)))");
    }
  }
}
