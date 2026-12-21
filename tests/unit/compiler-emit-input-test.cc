#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/green.hxx"
#include "compiler/syntax/parser.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"
#include "runtime/vm/program.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::Result;
using nacar::check::CheckOutput;
using nacar::check::Dependency;
using nacar::check::ElementKind;
using nacar::check::ElementType;
using nacar::check::Span;
using nacar::emit::emitProgram;
using nacar::syntax::NodeKind;
using nacar::syntax::ParseOutput;
using nacar::syntax::TokenKind;
using nacar::syntax::TokenParams;
using nacar::syntax::TreeBuilder;

constexpr auto SOURCE = std::string_view{"export component Deep {\n"
                                         "    property value: length = 1dp\n"
                                         "}\n"};
constexpr auto LITERAL = std::string_view{"1dp"};
constexpr auto MALFORMED = std::string_view{"emit.malformed-tree"};
constexpr auto INCONSISTENT = std::string_view{"emit.inconsistent-input"};
constexpr auto TYPE_MISMATCH = std::string_view{"emit.type-mismatch"};
constexpr auto TOO_LARGE = std::string_view{"emit.too-large"};
constexpr auto TOO_DEEP = std::string_view{"emit.too-deep"};
constexpr auto STACK_TOO_DEEP = std::string_view{"emit.stack-too-deep"};
constexpr auto UNSUPPORTED = std::string_view{"emit.unsupported-type"};
constexpr auto CALL = std::string_view{"emit.call"};
constexpr auto NOT_A_VALUE = std::string_view{"emit.not-a-value"};
constexpr auto UNRESOLVED = std::string_view{"emit.unresolved-name"};
constexpr auto OPAQUE_ELEMENT = std::string_view{"emit.opaque-element"};
constexpr auto OPAQUE_READ = std::string_view{"emit.opaque-read"};

struct Fixture
{
  ParseOutput parsed;
  CheckOutput checked;
};

struct PieceNode
{
  bool isNode = false;
  NodeKind node = NodeKind::file;
  TokenKind token = TokenKind::identifier;
  std::string text;
  std::uint32_t unit = 0;
  std::vector<std::size_t> children;
};

std::vector<PieceNode>& pieceNodes()
{
  static auto nodes = std::vector<PieceNode>{};
  return nodes;
}

struct Piece
{
  std::size_t index = 0;
};

Piece addPiece(PieceNode node)
{
  pieceNodes().push_back(std::move(node));
  return Piece{.index = pieceNodes().size() - 1};
}

struct Row
{
  std::string_view name;
  void (*mutate)(CheckOutput&);
  std::string_view code;
};

Fixture validFixture(std::string_view source)
{
  auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  REQUIRE(parsed->diagnostics.empty());
  auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  REQUIRE(checked->diagnostics.empty());
  return Fixture{.parsed = std::move(*parsed), .checked = std::move(*checked)};
}

std::string codeOf(const Result<nacar::vm::Program>& emitted)
{
  REQUIRE(!emitted.has_value());
  return std::string{emitted.error().definition->code};
}

Piece leaf(TokenKind kind, std::string text)
{
  auto node = PieceNode{};
  node.token = kind;
  node.text = std::move(text);
  return addPiece(std::move(node));
}

Piece numberLiteral(std::string text, std::uint32_t unit)
{
  auto number = PieceNode{};
  number.token = TokenKind::numberWithUnit;
  number.text = std::move(text);
  number.unit = unit;
  auto literal = PieceNode{};
  literal.isNode = true;
  literal.node = NodeKind::literal;
  literal.children.push_back(addPiece(std::move(number)).index);
  return addPiece(std::move(literal));
}

Piece branch(NodeKind kind, const std::vector<Piece>& children)
{
  auto node = PieceNode{};
  node.isNode = true;
  node.node = kind;
  for (const auto& child : children) {
    node.children.push_back(child.index);
  }
  return addPiece(std::move(node));
}

void build(TreeBuilder& builder, const Piece& root)
{
  const auto& nodes = pieceNodes();
  auto open = std::vector<std::pair<std::size_t, std::size_t>>{};
  const auto enter = [&](std::size_t index) {
    const auto& node = nodes[index];
    if (!node.isNode) {
      builder.token(TokenParams{.kind = node.token,
                                .text = node.text,
                                .leadingTrivia = {},
                                .unitLength = node.unit});
      return;
    }
    builder.startNode(node.node);
    open.emplace_back(index, std::size_t{0});
  };
  enter(root.index);
  while (!open.empty()) {
    const auto index = open.back().first;
    const auto next = open.back().second;
    const auto& node = nodes[index];
    if (next < node.children.size()) {
      ++open.back().second;
      enter(node.children[next]);
      continue;
    }
    builder.finishNode();
    open.pop_back();
  }
}

std::size_t textLength(const Piece& root)
{
  const auto& nodes = pieceNodes();
  auto total = std::size_t{0};
  auto pending = std::vector<std::size_t>{root.index};
  while (!pending.empty()) {
    const auto index = pending.back();
    pending.pop_back();
    const auto& node = nodes[index];
    if (!node.isNode) {
      total += node.text.size();
      continue;
    }
    pending.insert(pending.end(), node.children.begin(), node.children.end());
  }
  return total;
}

ParseOutput treeOf(const Piece& root)
{
  auto builder = TreeBuilder{};
  build(builder, root);
  auto tree = builder.finish();
  REQUIRE(tree.has_value());
  return ParseOutput{.tree = std::move(*tree), .diagnostics = {}};
}

struct Placed
{
  std::vector<Piece> expression;
  std::optional<Piece> condition;
};

ParseOutput withPlacement(const Fixture& fixture, Placed placed)
{
  const auto& span = fixture.checked.model.bindings.front().span;
  const auto begin = std::size_t{span.begin};
  const auto length = std::size_t{span.length};
  REQUIRE(SOURCE.substr(begin + length - LITERAL.size(), LITERAL.size()) ==
          LITERAL);
  auto member = std::vector<Piece>{
      leaf(TokenKind::identifier,
           std::string{SOURCE.substr(begin, length - LITERAL.size())})};
  for (const auto& piece : placed.expression) {
    member.push_back(piece);
  }
  auto tree = branch(NodeKind::propertyDecl, member);
  if (placed.condition) {
    tree = branch(NodeKind::whenBlock, {tree, *placed.condition});
  }
  auto suffix = std::string{SOURCE.substr(begin + length)};
  const auto total = begin + textLength(tree) + suffix.size();
  if (total < SOURCE.size()) {
    suffix.append(SOURCE.size() - total, ' ');
  }
  return treeOf(
      branch(NodeKind::file,
             {leaf(TokenKind::identifier, std::string{SOURCE.substr(0, begin)}),
              tree, leaf(TokenKind::identifier, std::move(suffix))}));
}

ParseOutput withExpression(const Fixture& fixture,
                           std::vector<Piece> expression)
{
  return withPlacement(fixture, Placed{.expression = std::move(expression),
                                       .condition = std::nullopt});
}

Piece chain(std::size_t operators)
{
  auto expression = numberLiteral(std::string{LITERAL}, 2);
  for (auto index = std::size_t{0}; index < operators; ++index) {
    expression =
        branch(NodeKind::binaryExpr, {numberLiteral(std::string{LITERAL}, 2),
                                      leaf(TokenKind::plus, "+"), expression});
  }
  return expression;
}

Piece literalNode(std::string text, std::uint32_t unit)
{
  return numberLiteral(std::move(text), unit);
}

Piece keywordLiteral(TokenKind kind, std::string text)
{
  return branch(NodeKind::literal, {leaf(kind, std::move(text))});
}

std::string emitCode(const ParseOutput& parsed, const CheckOutput& checked)
{
  return codeOf(emitProgram(parsed, checked));
}
}

TEST_CASE("a valid parse and check pair emits a program", "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  REQUIRE(fixture.checked.model.components.size() == 1);
  REQUIRE(fixture.checked.model.elements.size() == 1);
  REQUIRE(fixture.checked.model.bindings.size() == 1);
  REQUIRE(fixture.checked.model.properties.size() == 1);
  REQUIRE(!fixture.checked.model.storage.empty());
  REQUIRE(emitProgram(fixture.parsed, fixture.checked).has_value());
}

TEST_CASE("inconsistent model tables are refused before any index is used",
          "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  const auto rows = std::vector<Row>{
      Row{.name = "an import outside the source",
          .mutate =
              [](CheckOutput& m) {
                m.model.imports.push_back(Span{.begin = 1000U, .length = 1U});
              },
          .code = INCONSISTENT},
      Row{.name = "a component name outside the source",
          .mutate =
              [](CheckOutput& m) {
                m.model.components.front().name =
                    Span{.begin = 1000U, .length = 1U};
              },
          .code = INCONSISTENT},
      Row{.name = "a component whose properties are out of range",
          .mutate =
              [](CheckOutput& m) {
                m.model.components.front().propertyCount = 1000U;
              },
          .code = INCONSISTENT},
      Row{.name = "a property name outside the source",
          .mutate =
              [](CheckOutput& m) {
                m.model.properties.front().name =
                    Span{.begin = 1000U, .length = 1U};
              },
          .code = INCONSISTENT},
      Row{.name = "an element without a component",
          .mutate =
              [](CheckOutput& m) { m.model.elements.front().component = 1U; },
          .code = INCONSISTENT},
      Row{.name = "an element id outside the source",
          .mutate =
              [](CheckOutput& m) {
                m.model.elements.front().id =
                    Span{.begin = 1000U, .length = 1U};
              },
          .code = INCONSISTENT},
      Row{.name = "a catalog index out of range",
          .mutate =
              [](CheckOutput& m) {
                m.model.elements.front().type =
                    ElementType{.kind = ElementKind::catalog, .index = 100000U};
              },
          .code = INCONSISTENT},
      Row{.name = "a catalog slot count that differs from its entry",
          .mutate =
              [](CheckOutput& m) {
                m.model.elements.front().type =
                    ElementType{.kind = ElementKind::catalog, .index = 0U};
                m.model.elements.front().slotCount = 1000U;
              },
          .code = INCONSISTENT},
      Row{.name = "a component type index out of range",
          .mutate =
              [](CheckOutput& m) {
                m.model.elements.front().type =
                    ElementType{.kind = ElementKind::component, .index = 1U};
              },
          .code = INCONSISTENT},
      Row{.name = "a component type slot count that differs from its component",
          .mutate =
              [](CheckOutput& m) {
                m.model.elements.front().type =
                    ElementType{.kind = ElementKind::component, .index = 0U};
                m.model.elements.front().slotCount = 1U;
              },
          .code = INCONSISTENT},
      Row{.name = "a component root that is not one of its elements",
          .mutate =
              [](CheckOutput& m) { m.model.components.front().root = 1U; },
          .code = INCONSISTENT},
      Row{.name = "a component root that is not a component element",
          .mutate =
              [](CheckOutput& m) {
                m.model.elements.front().type =
                    ElementType{.kind = ElementKind::opaque, .index = 0U};
              },
          .code = INCONSISTENT},
      Row{.name = "a component root whose type names another component",
          .mutate =
              [](CheckOutput& m) {
                m.model.components.push_back(m.model.components.front());
                m.model.elements.front().type =
                    ElementType{.kind = ElementKind::component, .index = 1U};
              },
          .code = INCONSISTENT},
      Row{.name = "a root that belongs to another component",
          .mutate =
              [](CheckOutput& m) {
                m.model.components.push_back(m.model.components.front());
                m.model.components.back().root = 0U;
                m.model.elements.push_back(m.model.elements.front());
                m.model.elements.back().component = 1U;
              },
          .code = INCONSISTENT},
      Row{.name =
              "an element whose first slot does not follow the previous one",
          .mutate =
              [](CheckOutput& m) { m.model.elements.front().firstSlot = 1U; },
          .code = INCONSISTENT},
      Row{.name = "a storage table that does not cover every slot",
          .mutate = [](CheckOutput& m) { m.model.storage.push_back(0U); },
          .code = INCONSISTENT},
      Row{.name = "a storage group outside the slots",
          .mutate = [](CheckOutput& m) { m.model.storage.front() = 100000U; },
          .code = INCONSISTENT},
      Row{.name = "a binding span outside the source",
          .mutate =
              [](CheckOutput& m) {
                m.model.bindings.front().span =
                    Span{.begin = 1000U, .length = 1U};
              },
          .code = INCONSISTENT},
      Row{.name = "a binding without an element",
          .mutate =
              [](CheckOutput& m) { m.model.bindings.front().element = 1U; },
          .code = INCONSISTENT},
      Row{.name = "a binding target outside its element",
          .mutate =
              [](CheckOutput& m) { m.model.bindings.front().target = 100000U; },
          .code = INCONSISTENT},
      Row{.name = "a binding whose dependencies are out of range",
          .mutate =
              [](CheckOutput& m) {
                m.model.bindings.front().dependencyCount = 1U;
              },
          .code = INCONSISTENT},
      Row{.name = "a dependency without an element",
          .mutate =
              [](CheckOutput& m) {
                m.model.dependencyList.push_back(
                    Dependency{.element = 1U, .property = 0U});
                m.model.bindings.front().dependencyCount = 1U;
              },
          .code = INCONSISTENT},
      Row{.name = "a dependency property outside its element",
          .mutate =
              [](CheckOutput& m) {
                m.model.dependencyList.push_back(
                    Dependency{.element = 0U, .property = 100000U});
                m.model.bindings.front().dependencyCount = 1U;
              },
          .code = INCONSISTENT},
      Row{.name = "more bindings than the program allows",
          .mutate =
              [](CheckOutput& m) {
                const auto binding = m.model.bindings.front();
                m.model.bindings.resize(nacar::vm::MAX_BINDINGS + 1U, binding);
              },
          .code = TOO_LARGE},
      Row{.name = "more dependencies than the program allows",
          .mutate =
              [](CheckOutput& m) {
                m.model.dependencyList
                    .assign(std::size_t{nacar::vm::MAX_DEPENDENCIES} + 1U,
                            Dependency{.element = 0U, .property = 0U});
                m.model.bindings.front().dependencyCount =
                    nacar::vm::MAX_DEPENDENCIES + 1U;
              },
          .code = TOO_LARGE},
      Row{.name = "more slots than the program allows",
          .mutate =
              [](CheckOutput& m) {
                const auto slotCount = m.model.elements.front().slotCount;
                const auto base = m.model.elements.front();
                m.model.elements.clear();
                for (auto copy = std::uint32_t{0};
                     copy <= nacar::vm::MAX_SLOTS / slotCount; ++copy) {
                  auto element = base;
                  element.firstSlot = copy * slotCount;
                  m.model.elements.push_back(element);
                }
              },
          .code = TOO_LARGE},
  };
  for (const auto& row : rows) {
    INFO(std::string{row.name});
    auto checked = fixture.checked;
    row.mutate(checked);
    REQUIRE(emitCode(fixture.parsed, checked) == row.code);
  }
}

TEST_CASE("a member the model names but the tree lacks is inconsistent",
          "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  const auto tree =
      treeOf(branch(NodeKind::file,
                    {leaf(TokenKind::identifier, std::string{SOURCE})}));
  REQUIRE(emitCode(tree, fixture.checked) == INCONSISTENT);
}

TEST_CASE("a member without an expression is inconsistent", "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  REQUIRE(emitCode(withExpression(fixture, {}), fixture.checked) ==
          INCONSISTENT);
  REQUIRE(emitCode(withExpression(fixture, {branch(NodeKind::importDecl, {})}),
                   fixture.checked) == INCONSISTENT);
}

TEST_CASE("malformed expression shapes are refused as malformed trees",
          "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  const auto rows = std::vector<std::pair<std::string_view, Piece>>{
      {"a literal without a token", branch(NodeKind::literal, {})},
      {"a literal whose child is a node",
       branch(NodeKind::literal, {branch(NodeKind::nameExpr, {})})},
      {"a literal with two tokens",
       branch(NodeKind::literal, {leaf(TokenKind::integer, "1"),
                                  leaf(TokenKind::identifier, "x")})},
      {"a string literal shorter than two characters",
       branch(NodeKind::literal, {leaf(TokenKind::string, "\"")})},
      {"a unit longer than its literal text", literalNode("1", 2)},
      {"a unary with a non-unary operator",
       branch(NodeKind::unaryExpr,
              {leaf(TokenKind::plus, "+"), literalNode("1dp", 2)})},
      {"a unary without an operand",
       branch(NodeKind::unaryExpr, {leaf(TokenKind::minus, "-")})},
      {"a unary over a non-expression",
       branch(NodeKind::unaryExpr,
              {leaf(TokenKind::minus, "-"), branch(NodeKind::importDecl, {})})},
      {"a binary with an unknown operator",
       branch(NodeKind::binaryExpr,
              {literalNode("1dp", 2), leaf(TokenKind::identifier, "x"),
               literalNode("1dp", 2)})},
      {"a binary without a right operand",
       branch(NodeKind::binaryExpr,
              {literalNode("1dp", 2), leaf(TokenKind::plus, "+")})},
      {"a binary with an extra operand",
       branch(NodeKind::binaryExpr,
              {literalNode("1dp", 2), leaf(TokenKind::plus, "+"),
               literalNode("1dp", 2), literalNode("1dp", 2)})},
      {"a binary over a non-expression",
       branch(NodeKind::binaryExpr,
              {literalNode("1dp", 2), leaf(TokenKind::plus, "+"),
               branch(NodeKind::importDecl, {})})},
      {"a conditional without an else branch",
       branch(NodeKind::conditionalExpr,
              {keywordLiteral(TokenKind::keywordTrue, "true"),
               leaf(TokenKind::question, "?"), literalNode("1dp", 2)})},
      {"a conditional with the wrong separator",
       branch(NodeKind::conditionalExpr,
              {keywordLiteral(TokenKind::keywordTrue, "true"),
               leaf(TokenKind::identifier, "x"), literalNode("1dp", 2),
               leaf(TokenKind::identifier, "y"), literalNode("1dp", 2)})},
      {"a parenthesis without an expression",
       branch(NodeKind::parenExpr, {leaf(TokenKind::leftParen, "("),
                                    leaf(TokenKind::rightParen, ")")})},
      {"a parenthesis with the wrong closing token",
       branch(NodeKind::parenExpr,
              {leaf(TokenKind::leftParen, "("), literalNode("1dp", 2),
               leaf(TokenKind::identifier, "x")})},
      {"a parenthesis over a non-expression",
       branch(NodeKind::parenExpr, {leaf(TokenKind::leftParen, "("),
                                    branch(NodeKind::importDecl, {}),
                                    leaf(TokenKind::rightParen, ")")})},
  };
  for (const auto& [name, expression] : rows) {
    INFO(std::string{name});
    REQUIRE(emitCode(withExpression(fixture, {expression}), fixture.checked) ==
            MALFORMED);
  }
}

TEST_CASE("operand types are checked against the operator", "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  REQUIRE(emitCode(withExpression(fixture, {branch(NodeKind::unaryExpr,
                                                   {leaf(TokenKind::bang, "!"),
                                                    literalNode("1dp", 2)})}),
                   fixture.checked) == TYPE_MISMATCH);
  REQUIRE(
      emitCode(withExpression(fixture, {branch(NodeKind::conditionalExpr,
                                               {literalNode("1dp", 2),
                                                leaf(TokenKind::question, "?"),
                                                literalNode("1dp", 2),
                                                leaf(TokenKind::colon, ":"),
                                                literalNode("1dp", 2)})}),
               fixture.checked) == TYPE_MISMATCH);
  REQUIRE(
      emitCode(withExpression(
                   fixture,
                   {branch(NodeKind::conditionalExpr,
                           {keywordLiteral(TokenKind::keywordTrue, "true"),
                            leaf(TokenKind::question, "?"),
                            literalNode("1dp", 2), leaf(TokenKind::colon, ":"),
                            keywordLiteral(TokenKind::keywordTrue, "true")})}),
               fixture.checked) == TYPE_MISMATCH);
}

TEST_CASE("nesting exactly at the limit is accepted and one more is refused",
          "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  REQUIRE(emitCode(withExpression(fixture, {chain(95)}), fixture.checked) ==
          STACK_TOO_DEEP);
  REQUIRE(emitCode(withExpression(fixture, {chain(96)}), fixture.checked) ==
          TOO_DEEP);
}

TEST_CASE("every parser-accepted expression passes the emitter depth limit",
          "[compiler-emit]")
{
  auto largest = std::size_t{0};
  for (auto count = std::size_t{0}; count <= 120; ++count) {
    const auto shapes = std::vector<std::string>{
        [count] {
          auto text = std::string{"1dp"};
          for (auto index = std::size_t{0}; index < count; ++index) {
            text += " + 1dp";
          }
          return text;
        }(),
        std::string(count, '(') + "1dp" + std::string(count, ')'),
        std::string(count, '-') + "1dp",
        [count] {
          auto text = std::string{};
          for (auto index = std::size_t{0}; index < count; ++index) {
            text += "1dp + (";
          }
          return text + "1dp" + std::string(count, ')');
        }(),
    };
    for (const auto& expression : shapes) {
      const auto source = "export component Deep {\n    property value: "
                          "length = " +
                          expression + "\n}\n";
      const auto parsed = nacar::syntax::parse(source);
      REQUIRE(parsed.has_value());
      if (!parsed->diagnostics.empty()) {
        continue;
      }
      const auto checked = nacar::check::check(*parsed);
      REQUIRE(checked.has_value());
      if (!checked->diagnostics.empty()) {
        continue;
      }
      INFO(expression);
      REQUIRE(emitProgram(*parsed, *checked).has_value());
      largest = std::max(largest, count);
    }
  }
  REQUIRE(largest >= 90);
}

TEST_CASE("an element of unknown kind cannot carry slots", "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  auto checked = fixture.checked;
  const auto rootSlots = checked.model.elements.front().slotCount;
  auto unknown = nacar::check::ElementInfo{};
  unknown.span = checked.model.elements.front().span;
  unknown.type = ElementType{.kind = ElementKind::unknown,
                             .index = nacar::check::NO_INDEX};
  unknown.component = 0U;
  unknown.firstSlot = rootSlots;
  unknown.slotCount = 1U;
  checked.model.elements.push_back(unknown);
  checked.model.storage.push_back(0U);
  REQUIRE(emitCode(fixture.parsed, checked) == UNSUPPORTED);
}

TEST_CASE("a boolean where a length is due is a type mismatch",
          "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  const auto boolean = keywordLiteral(TokenKind::keywordTrue, "true");
  REQUIRE(emitCode(withExpression(fixture, {boolean}), fixture.checked) ==
          TYPE_MISMATCH);
  REQUIRE(emitCode(withPlacement(fixture, Placed{.expression = {boolean},
                                                 .condition = boolean}),
                   fixture.checked) == TYPE_MISMATCH);
}

TEST_CASE("a condition nested past the limit is refused as too deep",
          "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  REQUIRE(emitCode(withPlacement(fixture,
                                 Placed{.expression = {numberLiteral("1dp", 2)},
                                        .condition = chain(96)}),
                   fixture.checked) == TOO_DEEP);
}

TEST_CASE("each operator refuses an operand it cannot emit", "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  const auto literal = [] { return numberLiteral("1dp", 2); };
  const auto call = [] { return branch(NodeKind::callExpr, {}); };
  const auto rows = std::vector<std::pair<std::string_view, Piece>>{
      {"a unary minus over a call",
       branch(NodeKind::unaryExpr, {leaf(TokenKind::minus, "-"), call()})},
      {"a logical not over a call",
       branch(NodeKind::unaryExpr, {leaf(TokenKind::bang, "!"), call()})},
      {"a binary left operand that is a call",
       branch(NodeKind::binaryExpr,
              {call(), leaf(TokenKind::plus, "+"), literal()})},
      {"a binary right operand that is a call",
       branch(NodeKind::binaryExpr,
              {literal(), leaf(TokenKind::plus, "+"), call()})},
      {"a conditional condition that is a call",
       branch(NodeKind::conditionalExpr,
              {call(), leaf(TokenKind::question, "?"), literal(),
               leaf(TokenKind::colon, ":"), literal()})},
      {"a conditional then branch that is a call",
       branch(NodeKind::conditionalExpr,
              {keywordLiteral(TokenKind::keywordTrue, "true"),
               leaf(TokenKind::question, "?"), call(),
               leaf(TokenKind::colon, ":"), literal()})},
      {"a conditional else branch that is a call",
       branch(NodeKind::conditionalExpr,
              {keywordLiteral(TokenKind::keywordTrue, "true"),
               leaf(TokenKind::question, "?"), literal(),
               leaf(TokenKind::colon, ":"), call()})},
      {"a parenthesis over a call",
       branch(NodeKind::parenExpr, {leaf(TokenKind::leftParen, "("), call(),
                                    leaf(TokenKind::rightParen, ")")})},
  };
  for (const auto& [name, expression] : rows) {
    INFO(std::string{name});
    REQUIRE(emitCode(withExpression(fixture, {expression}), fixture.checked) ==
            CALL);
  }
  REQUIRE(emitCode(withExpression(fixture, {branch(NodeKind::unaryExpr,
                                                   {leaf(TokenKind::bang, "!"),
                                                    numberLiteral("0", 0)})}),
                   fixture.checked) == TYPE_MISMATCH);
}

TEST_CASE("a malformed operand in a typed position is refused as malformed",
          "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  const auto literal = [] { return numberLiteral("1dp", 2); };
  const auto malformed = std::vector<Piece>{
      branch(NodeKind::literal, {}),
      branch(NodeKind::unaryExpr, {leaf(TokenKind::minus, "-")}),
      branch(NodeKind::parenExpr, {leaf(TokenKind::leftParen, "("),
                                   leaf(TokenKind::rightParen, ")")}),
      branch(NodeKind::conditionalExpr,
             {literal(), leaf(TokenKind::question, "?"), literal()}),
      branch(NodeKind::binaryExpr, {literal(), leaf(TokenKind::plus, "+")}),
      branch(NodeKind::literal, {leaf(TokenKind::string, "\"")}),
      numberLiteral("1", 2),
  };
  for (const auto& bad : malformed) {
    REQUIRE(emitCode(withExpression(fixture,
                                    {branch(NodeKind::binaryExpr,
                                            {bad, leaf(TokenKind::plus, "+"),
                                             literal()})}),
                     fixture.checked) == MALFORMED);
    REQUIRE(
        emitCode(withExpression(fixture,
                                {branch(NodeKind::binaryExpr,
                                        {literal(), leaf(TokenKind::plus, "+"),
                                         bad})}),
                 fixture.checked) == MALFORMED);
  }
}

TEST_CASE("a zero branch of a conditional takes the unit of its sibling",
          "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  const auto zeroThen =
      branch(NodeKind::conditionalExpr,
             {keywordLiteral(TokenKind::keywordTrue, "true"),
              leaf(TokenKind::question, "?"), literalNode("0", 0),
              leaf(TokenKind::colon, ":"), literalNode("1dp", 2)});
  const auto zeroElse =
      branch(NodeKind::conditionalExpr,
             {keywordLiteral(TokenKind::keywordTrue, "true"),
              leaf(TokenKind::question, "?"), literalNode("1dp", 2),
              leaf(TokenKind::colon, ":"), literalNode("0", 0)});
  REQUIRE(emitProgram(withExpression(fixture, {zeroThen}), fixture.checked)
              .has_value());
  REQUIRE(emitProgram(withExpression(fixture, {zeroElse}), fixture.checked)
              .has_value());
}

TEST_CASE("names and literals that cannot be typed are refused",
          "[compiler-emit]")
{
  const auto fixture = validFixture(SOURCE);
  const auto literal = [] { return numberLiteral("1dp", 2); };
  REQUIRE(emitCode(withExpression(fixture,
                                  {branch(NodeKind::binaryExpr,
                                          {branch(NodeKind::nameExpr,
                                                  {leaf(TokenKind::identifier,
                                                        "nosuch")}),
                                           leaf(TokenKind::plus, "+"),
                                           literal()})}),
                   fixture.checked) == UNRESOLVED);
  REQUIRE(emitCode(withExpression(fixture,
                                  {branch(NodeKind::memberExpr,
                                          {leaf(TokenKind::identifier, "value"),
                                           leaf(TokenKind::dot, "."),
                                           leaf(TokenKind::identifier, "x")})}),
                   fixture.checked) == UNRESOLVED);
  REQUIRE(emitCode(withExpression(fixture, {branch(NodeKind::nameExpr,
                                                   {leaf(TokenKind::identifier,
                                                         "nosuch")})}),
                   fixture.checked) == UNRESOLVED);
  REQUIRE(emitCode(withExpression(fixture, {branch(NodeKind::binaryExpr,
                                                   {numberLiteral("1", 0),
                                                    leaf(TokenKind::plus, "+"),
                                                    literal()})}),
                   fixture.checked) == TYPE_MISMATCH);
  REQUIRE(emitCode(withExpression(
                       fixture,
                       {branch(NodeKind::binaryExpr,
                               {branch(NodeKind::memberExpr,
                                       {leaf(TokenKind::identifier, "value"),
                                        leaf(TokenKind::dot, "."),
                                        leaf(TokenKind::identifier, "x")}),
                                leaf(TokenKind::plus, "+"), literal()})}),
                   fixture.checked) == UNRESOLVED);
  REQUIRE(emitCode(withExpression(fixture, {numberLiteral("1", 0)}),
                   fixture.checked) == TYPE_MISMATCH);
  REQUIRE(
      emitCode(withExpression(fixture,
                              {branch(NodeKind::binaryExpr,
                                      {keywordLiteral(TokenKind::keywordTrue,
                                                      "true"),
                                       leaf(TokenKind::equalEqual, "=="),
                                       literal()})}),
               fixture.checked) == TYPE_MISMATCH);
  REQUIRE(
      emitCode(withExpression(fixture,
                              {branch(NodeKind::nameExpr,
                                      {leaf(TokenKind::identifier, "Deep")})}),
               fixture.checked) == NOT_A_VALUE);
}

TEST_CASE("a dependency on an opaque property is refused as an opaque read",
          "[compiler-emit]")
{
  auto fixture = validFixture(SOURCE);
  fixture.checked.model.dependencyList.push_back(
      nacar::check::Dependency{.element = 0U,
                               .property = nacar::check::OPAQUE_PROPERTY});
  fixture.checked.model.bindings.front().dependencyCount = 1U;
  REQUIRE(emitCode(fixture.parsed, fixture.checked) == OPAQUE_READ);
}

TEST_CASE("an element id names a member that the element lacks",
          "[compiler-emit]")
{
  auto fixture = validFixture(SOURCE);
  fixture.checked.model.elements.front().id =
      fixture.checked.model.components.front().name;
  REQUIRE(emitCode(withExpression(fixture,
                                  {branch(NodeKind::memberExpr,
                                          {leaf(TokenKind::identifier, "Deep"),
                                           leaf(TokenKind::dot, "."),
                                           leaf(TokenKind::identifier,
                                                "nosuch")})}),
                   fixture.checked) == UNRESOLVED);
}

TEST_CASE(
    "an opaque root is refused even when its child reads a component input",
    "[compiler-emit]")
{
  const auto source = std::string{R"(import nacar.ui { Chart }
export component Dash {
    in property gap: length
    Chart {
        Item {
            width: gap
        }
    }
}
)"};
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  REQUIRE(parsed->diagnostics.empty());
  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  INFO(std::string{checked->diagnostics.empty()
                       ? std::string_view{"none"}
                       : checked->diagnostics.front().code->code});
  REQUIRE(checked->diagnostics.empty());
  CHECK(codeOf(emitProgram(*parsed, *checked)) == OPAQUE_ELEMENT);
}
