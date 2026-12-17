#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "property.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/result.hxx>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::test::SeededRandom;
using nacar::test_support::checkProperty;
using nacar::test_support::PropertySpec;
using nacar::vm::Machine;
using nacar::vm::Opcode;
using nacar::vm::Program;
using nacar::vm::ValueType;

inline constexpr std::uint64_t PROPERTY_SEED = 0xE317A5C0DEULL;
inline constexpr std::size_t MAX_DEPTH = 4;
inline constexpr std::size_t NO_PARENT =
    std::numeric_limits<std::size_t>::max();
inline constexpr std::uint32_t FIRST_PROPERTY_SLOT = 5;
inline constexpr std::uint32_t LENGTH_A_SLOT = FIRST_PROPERTY_SLOT;
inline constexpr std::uint32_t LENGTH_B_SLOT = FIRST_PROPERTY_SLOT + 1;
inline constexpr std::uint32_t FLAG_SLOT = FIRST_PROPERTY_SLOT + 2;
inline constexpr std::uint32_t LABEL_SLOT = FIRST_PROPERTY_SLOT + 3;
inline constexpr std::uint32_t TICK_SLOT = FIRST_PROPERTY_SLOT + 4;
inline constexpr std::uint32_t RESULT_SLOT = FIRST_PROPERTY_SLOT + 5;
inline constexpr std::int64_t LARGEST =
    std::numeric_limits<std::int64_t>::max();
inline constexpr std::int64_t SMALLEST =
    std::numeric_limits<std::int64_t>::min();
inline constexpr std::int64_t MICRO_PER_DP = 1000000;
inline constexpr std::int64_t MILLIS_PER_SECOND = 1000;
inline constexpr auto LABELS =
    std::array<std::string_view, 4>{"", "a", "ab", "b"};
inline constexpr auto KINDS =
    std::array<ValueType, 4>{ValueType::length, ValueType::duration,
                             ValueType::boolean, ValueType::string};

enum class Op : std::uint8_t
{
  source,
  literal,
  zero,
  add,
  subtract,
  negate,
  multiplyZero,
  divideZero,
  conditional,
  logicalNot,
  logicalAnd,
  logicalOr,
  less,
  lessEqual,
  greater,
  greaterEqual,
  equal,
  notEqual,
  concatenate
};

struct Value
{
  std::int64_t number = 0;
  std::string text;
};

struct Inputs
{
  std::int64_t lengthA = 0;
  std::int64_t lengthB = 0;
  bool flag = false;
  std::string label;
  std::int64_t tick = 0;
};

struct Node
{
  ValueType type = ValueType::length;
  Op op = Op::literal;
  std::uint32_t source = 0;
  std::int64_t number = 0;
  std::string literal;
  std::string text;
  std::vector<std::size_t> operands;
};

struct Shape
{
  Op op = Op::add;
  std::vector<ValueType> children;
};

struct Frame
{
  std::size_t parent = NO_PARENT;
  std::size_t slot = 0;
  ValueType type = ValueType::length;
  std::size_t depth = 0;
};

struct Case
{
  Inputs inputs;
  ValueType type = ValueType::length;
  std::vector<Node> nodes;
  std::string source;
};

std::string_view typeName(ValueType type)
{
  switch (type) {
    case ValueType::boolean:
      return "bool";
    case ValueType::string:
      return "string";
    case ValueType::length:
      return "length";
    case ValueType::duration:
      return "duration";
    case ValueType::color:
      return "color";
  }
  return "length";
}

std::int64_t randomNumber(SeededRandom& random)
{
  constexpr auto EXTREMES =
      std::array<std::int64_t, 6>{0, 1, -1, LARGEST, SMALLEST, LARGEST - 1};
  if (random.below(3) == 0) {
    return EXTREMES.at(random.below(EXTREMES.size()));
  }
  return random.between(-9000000, 9000000);
}

Node sourceNode(ValueType type, std::uint32_t source, std::string name)
{
  return Node{.type = type,
              .op = Op::source,
              .source = source,
              .number = 0,
              .literal = {},
              .text = std::move(name),
              .operands = {}};
}

Node literalNode(ValueType type, std::int64_t number, std::string text)
{
  return Node{.type = type,
              .op = Op::literal,
              .source = 0,
              .number = number,
              .literal = {},
              .text = std::move(text),
              .operands = {}};
}

Node stringNode(std::string_view value)
{
  return Node{.type = ValueType::string,
              .op = Op::literal,
              .source = 0,
              .number = 0,
              .literal = std::string{value},
              .text = "\"" + std::string{value} + "\"",
              .operands = {}};
}

Node zeroNode(ValueType type)
{
  return Node{.type = type,
              .op = Op::zero,
              .source = 0,
              .number = 0,
              .literal = {},
              .text = "0",
              .operands = {}};
}

Node leafNode(SeededRandom& random, ValueType type)
{
  switch (type) {
    case ValueType::length:
      switch (random.below(4)) {
        case 0:
          return sourceNode(type, 0, "lenA");
        case 1:
          return sourceNode(type, 1, "lenB");
        case 2:
          return zeroNode(type);
        default: {
          const auto whole = static_cast<std::int64_t>(random.below(10));
          return literalNode(type, whole * MICRO_PER_DP,
                             std::to_string(whole) + "dp");
        }
      }
    case ValueType::duration:
      switch (random.below(4)) {
        case 0:
          return sourceNode(type, 4, "tick");
        case 1:
          return zeroNode(type);
        case 2: {
          const auto millis = static_cast<std::int64_t>(random.below(1000));
          return literalNode(type, millis, std::to_string(millis) + "ms");
        }
        default: {
          const auto seconds = static_cast<std::int64_t>(random.below(6));
          return literalNode(type, seconds * MILLIS_PER_SECOND,
                             std::to_string(seconds) + "s");
        }
      }
    case ValueType::boolean:
      switch (random.below(4)) {
        case 0:
          return sourceNode(type, 2, "flag");
        case 1:
          return literalNode(type, 1, "true");
        default:
          return literalNode(type, 0, "false");
      }
    case ValueType::string:
      if (random.below(2) == 0) {
        return sourceNode(type, 3, "label");
      }
      return stringNode(LABELS.at(random.below(LABELS.size())));
    case ValueType::color:
      break;
  }
  return zeroNode(ValueType::length);
}

Shape operatorShape(SeededRandom& random, ValueType type)
{
  const auto choice = random.below(6);
  switch (type) {
    case ValueType::length:
    case ValueType::duration:
      switch (choice) {
        case 0:
          return Shape{.op = Op::add, .children = {type, type}};
        case 1:
          return Shape{.op = Op::subtract, .children = {type, type}};
        case 2:
          return Shape{.op = Op::negate, .children = {type}};
        case 3:
          return Shape{.op = Op::multiplyZero, .children = {type}};
        case 4:
          return Shape{.op = Op::divideZero, .children = {type}};
        default:
          return Shape{.op = Op::conditional,
                       .children = {ValueType::boolean, type, type}};
      }
    case ValueType::boolean:
      switch (random.below(10)) {
        case 0:
          return Shape{.op = Op::logicalNot, .children = {ValueType::boolean}};
        case 1:
          return Shape{.op = Op::logicalAnd,
                       .children = {ValueType::boolean, ValueType::boolean}};
        case 2:
          return Shape{.op = Op::logicalOr,
                       .children = {ValueType::boolean, ValueType::boolean}};
        case 3:
          return Shape{.op = Op::less,
                       .children = {ValueType::length, ValueType::length}};
        case 4:
          return Shape{.op = Op::lessEqual,
                       .children = {ValueType::length, ValueType::length}};
        case 5:
          return Shape{.op = Op::greater,
                       .children = {ValueType::duration, ValueType::duration}};
        case 6:
          return Shape{.op = Op::greaterEqual,
                       .children = {ValueType::duration, ValueType::duration}};
        case 7:
          return Shape{.op = Op::equal,
                       .children = {ValueType::string, ValueType::string}};
        case 8:
          return Shape{.op = Op::notEqual,
                       .children = {ValueType::length, ValueType::length}};
        default:
          return Shape{.op = Op::conditional,
                       .children = {ValueType::boolean, ValueType::boolean,
                                    ValueType::boolean}};
      }
    case ValueType::string:
      if (random.below(2) == 0) {
        return Shape{.op = Op::concatenate,
                     .children = {ValueType::string, ValueType::string}};
      }
      return Shape{.op = Op::conditional,
                   .children = {ValueType::boolean, ValueType::string,
                                ValueType::string}};
    case ValueType::color:
      break;
  }
  return Shape{};
}

std::string_view infixSymbol(Op op)
{
  switch (op) {
    case Op::add:
    case Op::concatenate:
      return "+";
    case Op::subtract:
      return "-";
    case Op::logicalAnd:
      return "&&";
    case Op::logicalOr:
      return "||";
    case Op::less:
      return "<";
    case Op::lessEqual:
      return "<=";
    case Op::greater:
      return ">";
    case Op::greaterEqual:
      return ">=";
    case Op::equal:
      return "==";
    case Op::notEqual:
      return "!=";
    default:
      return "";
  }
}

std::string render(const std::vector<Node>& nodes, const Node& node)
{
  const auto child = [&](std::size_t slot) -> const std::string& {
    return nodes[node.operands[slot]].text;
  };
  switch (node.op) {
    case Op::negate:
      return "(-" + child(0) + ")";
    case Op::logicalNot:
      return "(!" + child(0) + ")";
    case Op::multiplyZero:
      return "(" + child(0) + " * 0)";
    case Op::divideZero:
      return "(" + child(0) + " / 0)";
    case Op::conditional:
      return "(" + child(0) + " ? " + child(1) + " : " + child(2) + ")";
    default:
      return "(" + child(0) + " " + std::string{infixSymbol(node.op)} + " " +
             child(1) + ")";
  }
}

std::vector<Node> generateTree(SeededRandom& random, ValueType type,
                               std::size_t depth)
{
  auto nodes = std::vector<Node>{};
  auto frames = std::vector<Frame>{
      Frame{.parent = NO_PARENT, .slot = 0, .type = type, .depth = depth}};
  while (!frames.empty()) {
    const auto frame = frames.back();
    frames.pop_back();
    const auto index = nodes.size();
    if (frame.parent != NO_PARENT) {
      nodes[frame.parent].operands[frame.slot] = index;
    }
    if (frame.depth == 0 || random.below(3) == 0) {
      nodes.push_back(leafNode(random, frame.type));
      continue;
    }
    const auto shape = operatorShape(random, frame.type);
    nodes.push_back(
        Node{.type = frame.type,
             .op = shape.op,
             .source = 0,
             .number = 0,
             .literal = {},
             .text = {},
             .operands = std::vector<std::size_t>(shape.children.size(), 0)});
    for (auto slot = shape.children.size(); slot > 0; --slot) {
      frames.push_back(Frame{.parent = index,
                             .slot = slot - 1,
                             .type = shape.children.at(slot - 1),
                             .depth = frame.depth - 1});
    }
  }
  for (auto index = nodes.size(); index > 0; --index) {
    if (nodes[index - 1].op != Op::source &&
        nodes[index - 1].op != Op::literal && nodes[index - 1].op != Op::zero) {
      nodes[index - 1].text = render(nodes, nodes[index - 1]);
    }
  }
  return nodes;
}

Value sourceValue(const Inputs& inputs, std::uint32_t source)
{
  switch (source) {
    case 0:
      return Value{.number = inputs.lengthA, .text = {}};
    case 1:
      return Value{.number = inputs.lengthB, .text = {}};
    case 2:
      return Value{.number = inputs.flag ? 1 : 0, .text = {}};
    case 3:
      return Value{.number = 0, .text = inputs.label};
    default:
      return Value{.number = inputs.tick, .text = {}};
  }
}

std::int64_t saturatedSum(std::int64_t left, std::int64_t right)
{
  const auto wrapped = static_cast<std::int64_t>(
      static_cast<std::uint64_t>(left) + static_cast<std::uint64_t>(right));
  const auto overflowed =
      (left < 0) == (right < 0) && (wrapped < 0) != (left < 0);
  if (overflowed) {
    return left < 0 ? SMALLEST : LARGEST;
  }
  return wrapped;
}

std::int64_t saturatedDifference(std::int64_t left, std::int64_t right)
{
  const auto wrapped = static_cast<std::int64_t>(
      static_cast<std::uint64_t>(left) - static_cast<std::uint64_t>(right));
  const auto overflowed =
      (left < 0) != (right < 0) && (wrapped < 0) != (left < 0);
  if (overflowed) {
    return left < 0 ? SMALLEST : LARGEST;
  }
  return wrapped;
}

std::int64_t saturatedNegation(std::int64_t value)
{
  return saturatedDifference(std::int64_t{0}, value);
}

Value applyNode(const std::vector<Node>& nodes, const Node& node,
                const Inputs& inputs, const std::vector<Value>& values)
{
  const auto operand = [&](std::size_t slot) -> const Value& {
    return values[node.operands[slot]];
  };
  switch (node.op) {
    case Op::source:
      return sourceValue(inputs, node.source);
    case Op::literal:
      return Value{.number = node.number, .text = node.literal};
    case Op::zero:
    case Op::multiplyZero:
    case Op::divideZero:
      return Value{.number = 0, .text = {}};
    case Op::add:
      return Value{.number = saturatedSum(operand(0).number, operand(1).number),
                   .text = {}};
    case Op::subtract:
      return Value{.number = saturatedDifference(operand(0).number,
                                                 operand(1).number),
                   .text = {}};
    case Op::negate:
      return Value{.number = saturatedNegation(operand(0).number), .text = {}};
    case Op::conditional:
      return operand(0).number != 0 ? operand(1) : operand(2);
    case Op::logicalNot:
      return Value{.number = operand(0).number == 0 ? 1 : 0, .text = {}};
    case Op::logicalAnd:
      return Value{.number = (operand(0).number != 0 && operand(1).number != 0)
                                 ? 1
                                 : 0,
                   .text = {}};
    case Op::logicalOr:
      return Value{.number = (operand(0).number != 0 || operand(1).number != 0)
                                 ? 1
                                 : 0,
                   .text = {}};
    case Op::less:
      return Value{.number = operand(0).number < operand(1).number ? 1 : 0,
                   .text = {}};
    case Op::lessEqual:
      return Value{.number = operand(0).number <= operand(1).number ? 1 : 0,
                   .text = {}};
    case Op::greater:
      return Value{.number = operand(0).number > operand(1).number ? 1 : 0,
                   .text = {}};
    case Op::greaterEqual:
      return Value{.number = operand(0).number >= operand(1).number ? 1 : 0,
                   .text = {}};
    case Op::equal:
    case Op::notEqual: {
      const auto same = nodes[node.operands[0]].type == ValueType::string
                            ? operand(0).text == operand(1).text
                            : operand(0).number == operand(1).number;
      return Value{.number = (same == (node.op == Op::equal)) ? 1 : 0,
                   .text = {}};
    }
    case Op::concatenate:
      return Value{.number = 0, .text = operand(0).text + operand(1).text};
  }
  return Value{};
}

Value evaluateTree(const std::vector<Node>& nodes, const Inputs& inputs)
{
  auto values = std::vector<Value>(nodes.size());
  for (auto index = nodes.size(); index > 0; --index) {
    values[index - 1] = applyNode(nodes, nodes[index - 1], inputs, values);
  }
  return values.front();
}

Case generateCase(SeededRandom& random)
{
  auto generated = Case{};
  generated.inputs =
      Inputs{.lengthA = randomNumber(random),
             .lengthB = randomNumber(random),
             .flag = random.below(2) == 0,
             .label = std::string{LABELS.at(random.below(LABELS.size()))},
             .tick = randomNumber(random)};
  generated.type = KINDS.at(random.below(KINDS.size()));
  generated.nodes = generateTree(random, generated.type, MAX_DEPTH);
  generated.source = "export component Prop {\n"
                     "    in property lenA: length\n"
                     "    in property lenB: length\n"
                     "    in property flag: bool\n"
                     "    in property label: string\n"
                     "    in property tick: duration\n"
                     "    property result: " +
                     std::string{typeName(generated.type)} + " = " +
                     generated.nodes.front().text + "\n}\n";
  return generated;
}

std::optional<std::string> dependencyMismatch(const Program& program)
{
  for (const auto& binding : program.bindings) {
    auto loads = std::set<std::uint32_t>{};
    for (auto index = binding.codeBegin;
         index < binding.codeBegin + binding.codeCount; ++index) {
      const auto& instruction = program.code.at(index);
      if (instruction.opcode == Opcode::load) {
        loads.insert(instruction.operand);
      }
    }
    auto dependencies = std::set<std::uint32_t>{};
    for (auto index = binding.dependencyBegin;
         index < binding.dependencyBegin + binding.dependencyCount; ++index) {
      dependencies.insert(program.groups.at(program.dependencies.at(index)));
    }
    if (loads != dependencies) {
      return "binding for slot " + std::to_string(binding.target) +
             " loads differ from its dependency set";
    }
  }
  return std::nullopt;
}

std::optional<std::string> writeInputs(Machine& machine, const Inputs& inputs)
{
  if (!machine.begin().has_value()) {
    return "begin failed";
  }
  if (!machine.writeLength(LENGTH_A_SLOT, inputs.lengthA).has_value() ||
      !machine.writeLength(LENGTH_B_SLOT, inputs.lengthB).has_value() ||
      !machine.writeBool(FLAG_SLOT, inputs.flag).has_value() ||
      !machine.writeString(LABEL_SLOT, inputs.label).has_value() ||
      !machine.writeDuration(TICK_SLOT, inputs.tick).has_value()) {
    return "write failed";
  }
  if (!machine.commit().has_value()) {
    return "commit failed";
  }
  return std::nullopt;
}

std::optional<std::string> compareResult(const Machine& machine, ValueType type,
                                         const Value& expected)
{
  if (type == ValueType::string) {
    const auto actual = machine.text(RESULT_SLOT);
    if (!actual.has_value() || *actual != expected.text) {
      return "string result differs from the oracle";
    }
    return std::nullopt;
  }
  const auto actual = machine.number(RESULT_SLOT);
  if (!actual.has_value() || *actual != expected.number) {
    return "number result differs from the oracle: got " +
           (actual.has_value() ? std::to_string(*actual)
                               : std::string{"error"}) +
           " expected " + std::to_string(expected.number);
  }
  return std::nullopt;
}

std::optional<std::string> runCase(const Case& input)
{
  const auto parsed = nacar::syntax::parse(input.source);
  if (!parsed.has_value() || !parsed->diagnostics.empty()) {
    return "parse rejected " + input.source;
  }
  const auto checked = nacar::check::check(*parsed);
  if (!checked.has_value() || !checked->diagnostics.empty()) {
    return "checker rejected " + input.source;
  }
  const auto emitted = nacar::emit::emitProgram(*parsed, *checked);
  if (!emitted.has_value()) {
    return "emit failed " + std::string{emitted.error().definition->code} +
           " for " + input.source;
  }
  if (emitted->slotTypes.size() <= RESULT_SLOT ||
      emitted->slotTypes.at(RESULT_SLOT) != input.type) {
    return "result slot has the wrong type for " + input.source;
  }
  if (auto mismatch = dependencyMismatch(*emitted); mismatch.has_value()) {
    return *mismatch + " in " + input.source;
  }
  const auto bytes = nacar::vm::encodeBlob(*emitted);
  if (!bytes.has_value()) {
    return "encode failed for " + input.source;
  }
  auto machine = nacar::vm::loadBlob(*bytes);
  if (!machine.has_value()) {
    return "load failed for " + input.source;
  }
  if (auto written = writeInputs(**machine, input.inputs);
      written.has_value()) {
    return *written + " for " + input.source;
  }
  return compareResult(**machine, input.type,
                       evaluateTree(input.nodes, input.inputs));
}
}

TEST_CASE(
    "random well-typed expressions match the oracle after load and commit",
    "[compiler-emit][property]")
{
  checkProperty(
      PropertySpec{.name = "compiler-emit expressions",
                   .seed = PROPERTY_SEED,
                   .generate =
                       [](SeededRandom& random) {
                         return generateCase(random);
                       },
                   .check = [](const Case& input) { return runCase(input); }});
}
