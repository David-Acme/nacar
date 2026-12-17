#include "compiler/check/check.hxx"
#include "compiler/check/color-literal.hxx"
#include "compiler/check/green-walk.hxx"
#include "compiler/check/number-literal.hxx"
#include "compiler/emit/emit-errors.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/green.hxx"
#include "compiler/syntax/token-kind.hxx"
#include "runtime/vm/program.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <vector>

namespace nacar::emit
{
namespace
{
struct BinaryParts
{
  std::optional<syntax::TokenKind> op;
  std::optional<check::Cursor> left;
  std::optional<check::Cursor> right;
};

bool isBinaryOperator(syntax::TokenKind kind)
{
  switch (kind) {
    case syntax::TokenKind::plus:
    case syntax::TokenKind::minus:
    case syntax::TokenKind::star:
    case syntax::TokenKind::slash:
    case syntax::TokenKind::less:
    case syntax::TokenKind::lessEqual:
    case syntax::TokenKind::greater:
    case syntax::TokenKind::greaterEqual:
    case syntax::TokenKind::equalEqual:
    case syntax::TokenKind::bangEqual:
    case syntax::TokenKind::ampAmp:
    case syntax::TokenKind::pipePipe:
      return true;
    default:
      return false;
  }
}

std::vector<check::Cursor> childrenOf(const check::Cursor& node)
{
  auto children = std::vector<check::Cursor>{};
  auto stream = check::ChildStream{node};
  while (!stream.done()) {
    children.push_back(stream.next());
  }
  return children;
}

BinaryParts binaryParts(const check::Cursor& node)
{
  auto parts = BinaryParts{};
  const auto children = childrenOf(node);
  if (children.size() != 3 || !check::isNode(children[0]) ||
      !check::isToken(children[1]) || !check::isNode(children[2]) ||
      !isBinaryOperator(check::tokenKindOf(children[1]))) {
    return parts;
  }
  parts.left = children[0];
  parts.op = check::tokenKindOf(children[1]);
  parts.right = children[2];
  return parts;
}

struct UnaryParts
{
  std::optional<syntax::TokenKind> op;
  std::optional<check::Cursor> operand;
};

UnaryParts unaryParts(const check::Cursor& node)
{
  auto parts = UnaryParts{};
  const auto children = childrenOf(node);
  if (children.size() != 2 || !check::isToken(children[0]) ||
      !check::isNode(children[1])) {
    return parts;
  }
  const auto op = check::tokenKindOf(children[0]);
  if (op != syntax::TokenKind::bang && op != syntax::TokenKind::minus) {
    return parts;
  }
  parts.op = op;
  parts.operand = children[1];
  return parts;
}

struct ConditionalParts
{
  std::optional<check::Cursor> condition;
  std::optional<check::Cursor> thenPart;
  std::optional<check::Cursor> elsePart;
};

ConditionalParts conditionalParts(const check::Cursor& node)
{
  auto parts = ConditionalParts{};
  const auto children = childrenOf(node);
  if (children.size() != 5 || !check::isNode(children[0]) ||
      !check::isToken(children[1]) ||
      check::tokenKindOf(children[1]) != syntax::TokenKind::question ||
      !check::isNode(children[2]) || !check::isToken(children[3]) ||
      check::tokenKindOf(children[3]) != syntax::TokenKind::colon ||
      !check::isNode(children[4])) {
    return parts;
  }
  parts.condition = children[0];
  parts.thenPart = children[2];
  parts.elsePart = children[4];
  return parts;
}

std::optional<check::Cursor> parenInner(const check::Cursor& node)
{
  const auto children = childrenOf(node);
  if (children.size() != 3 || !check::isToken(children[0]) ||
      check::tokenKindOf(children[0]) != syntax::TokenKind::leftParen ||
      !check::isNode(children[1]) || !check::isToken(children[2]) ||
      check::tokenKindOf(children[2]) != syntax::TokenKind::rightParen) {
    return std::nullopt;
  }
  return children[1];
}

std::optional<check::Cursor> literalToken(const check::Cursor& node)
{
  const auto children = childrenOf(node);
  if (children.size() != 1 || !check::isToken(children[0])) {
    return std::nullopt;
  }
  return children[0];
}

bool isUnit(check::Type type)
{
  return type.kind == check::TypeKind::length ||
         type.kind == check::TypeKind::duration;
}

bool isZero(check::Type type)
{
  return type.kind == check::TypeKind::zero;
}

std::optional<vm::ValueType> unitOf(check::Type type)
{
  if (type.kind == check::TypeKind::length) {
    return vm::ValueType::length;
  }
  if (type.kind == check::TypeKind::duration) {
    return vm::ValueType::duration;
  }
  return std::nullopt;
}

check::Type arithmeticResult(check::Type left, check::Type right)
{
  if (isZero(left) && isZero(right)) {
    return left;
  }
  return isUnit(left) ? left : right;
}

check::Type branchResult(check::Type then, check::Type otherwise)
{
  if (then == otherwise) {
    return then;
  }
  if (isZero(then) && isUnit(otherwise)) {
    return otherwise;
  }
  if (isZero(otherwise) && isUnit(then)) {
    return then;
  }
  return then;
}

std::string unescape(std::string_view text)
{
  auto result = std::string{};
  result.reserve(text.size());
  for (auto index = std::size_t{0}; index < text.size(); ++index) {
    if (text[index] == '\\' && index + 1 < text.size()) {
      ++index;
    }
    result.push_back(text[index]);
  }
  return result;
}
}

Result<check::Type> Emitter::typeOf(std::uint32_t element,
                                    const check::Cursor& node)
{
  switch (check::nodeKindOf(node)) {
    case syntax::NodeKind::literal: {
      const auto token = literalToken(node);
      if (!token) {
        return fail(emit_errors::MALFORMED_TREE);
      }
      switch (check::tokenKindOf(*token)) {
        case syntax::TokenKind::keywordTrue:
        case syntax::TokenKind::keywordFalse:
          return check::Type{.kind = check::TypeKind::boolean};
        case syntax::TokenKind::string:
          if (check::tokenTextOf(*token).size() < 2) {
            return fail(emit_errors::MALFORMED_TREE);
          }
          return check::Type{.kind = check::TypeKind::string};
        case syntax::TokenKind::colorLiteral:
          if (check::classifyColor(check::tokenTextOf(*token)).cls !=
              check::ColorClass::valid) {
            return fail(emit_errors::MALFORMED_TREE);
          }
          return check::Type{.kind = check::TypeKind::color};
        default:
          break;
      }
      const auto text = check::tokenTextOf(*token);
      const auto unit =
          static_cast<std::size_t>(check::tokenOf(*token).unitLength());
      if (unit > text.size()) {
        return fail(emit_errors::MALFORMED_TREE);
      }
      const auto split = text.size() - unit;
      const auto number =
          check::classifyNumber(text.substr(0, split), text.substr(split));
      switch (number.cls) {
        case check::NumberClass::zero:
          return check::Type{.kind = check::TypeKind::zero};
        case check::NumberClass::length:
          return check::Type{.kind = check::TypeKind::length};
        case check::NumberClass::duration:
          return check::Type{.kind = check::TypeKind::duration};
        default:
          return fail(emit_errors::TYPE_MISMATCH, std::string{text});
      }
    }
    case syntax::NodeKind::nameExpr:
    case syntax::NodeKind::memberExpr: {
      auto name = resolvePath(element, node);
      if (!name) {
        return tl::unexpected(name.error());
      }
      if (name->kind == Name::Kind::none) {
        return fail(emit_errors::UNRESOLVED_NAME);
      }
      if (name->kind != Name::Kind::property) {
        return fail(name->kind == Name::Kind::opaque ||
                            name->kind == Name::Kind::importedValue
                        ? emit_errors::OPAQUE_READ
                        : emit_errors::NOT_A_VALUE);
      }
      if (auto supported = valueTypeOf(name->type, vm::ValueType::length);
          !supported) {
        return tl::unexpected(supported.error());
      }
      return name->type;
    }
    case syntax::NodeKind::unaryExpr: {
      const auto parts = unaryParts(node);
      if (!parts.op || !parts.operand) {
        return fail(emit_errors::MALFORMED_TREE);
      }
      if (*parts.op == syntax::TokenKind::bang) {
        return check::Type{.kind = check::TypeKind::boolean};
      }
      return typeOf(element, *parts.operand);
    }
    case syntax::NodeKind::binaryExpr:
      return typeOfBinary(element, node);
    case syntax::NodeKind::parenExpr: {
      const auto inner = parenInner(node);
      if (!inner) {
        return fail(emit_errors::MALFORMED_TREE);
      }
      return typeOf(element, *inner);
    }
    case syntax::NodeKind::conditionalExpr: {
      const auto parts = conditionalParts(node);
      if (!parts.thenPart || !parts.elsePart) {
        return fail(emit_errors::MALFORMED_TREE);
      }
      auto thenType = typeOf(element, *parts.thenPart);
      if (!thenType) {
        return tl::unexpected(thenType.error());
      }
      auto elseType = typeOf(element, *parts.elsePart);
      if (!elseType) {
        return tl::unexpected(elseType.error());
      }
      return branchResult(*thenType, *elseType);
    }
    case syntax::NodeKind::callExpr:
      return fail(emit_errors::CALL_NOT_BUILT);
    default:
      return fail(emit_errors::MALFORMED_TREE);
  }
}

Result<check::Type> Emitter::typeOfBinary(std::uint32_t element,
                                          const check::Cursor& node)
{
  const auto parts = binaryParts(node);
  if (!parts.op || !parts.left || !parts.right) {
    return fail(emit_errors::MALFORMED_TREE);
  }
  auto left = typeOf(element, *parts.left);
  if (!left) {
    return tl::unexpected(left.error());
  }
  auto right = typeOf(element, *parts.right);
  if (!right) {
    return tl::unexpected(right.error());
  }
  switch (*parts.op) {
    case syntax::TokenKind::plus:
      if (left->kind == check::TypeKind::string &&
          right->kind == check::TypeKind::string) {
        return check::Type{.kind = check::TypeKind::string};
      }
      return arithmeticResult(*left, *right);
    case syntax::TokenKind::minus:
    case syntax::TokenKind::star:
    case syntax::TokenKind::slash:
      return arithmeticResult(*left, *right);
    default:
      return check::Type{.kind = check::TypeKind::boolean};
  }
}

Result<vm::ValueType> Emitter::emitExpression(std::uint32_t element,
                                              const check::Cursor& node,
                                              vm::ValueType context)
{
  switch (check::nodeKindOf(node)) {
    case syntax::NodeKind::literal:
      return emitLiteral(node, context);
    case syntax::NodeKind::nameExpr:
    case syntax::NodeKind::memberExpr:
      return emitName(element, node);
    case syntax::NodeKind::unaryExpr:
      return emitUnary(element, node, context);
    case syntax::NodeKind::binaryExpr:
      return emitBinary(element, node, context);
    case syntax::NodeKind::parenExpr: {
      const auto inner = parenInner(node);
      if (!inner) {
        return fail(emit_errors::MALFORMED_TREE);
      }
      return emitExpression(element, *inner, context);
    }
    case syntax::NodeKind::conditionalExpr:
      return emitConditional(element, node, context);
    case syntax::NodeKind::callExpr:
      return fail(emit_errors::CALL_NOT_BUILT);
    default:
      return fail(emit_errors::MALFORMED_TREE);
  }
}

Result<vm::ValueType> Emitter::emitLiteral(const check::Cursor& node,
                                           vm::ValueType context)
{
  const auto token = literalToken(node);
  if (!token) {
    return fail(emit_errors::MALFORMED_TREE);
  }
  switch (check::tokenKindOf(*token)) {
    case syntax::TokenKind::keywordTrue:
    case syntax::TokenKind::keywordFalse:
      push(vm::Opcode::pushConstant, vm::ValueType::boolean,
           constantIndex(
               vm::Constant{.type = vm::ValueType::boolean,
                            .number = check::tokenKindOf(*token) ==
                                              syntax::TokenKind::keywordTrue
                                          ? 1
                                          : 0,
                            .text = {}}),
           1);
      return vm::ValueType::boolean;
    case syntax::TokenKind::string: {
      const auto text = check::tokenTextOf(*token);
      if (text.size() < 2) {
        return fail(emit_errors::MALFORMED_TREE);
      }
      push(vm::Opcode::pushConstant, vm::ValueType::string,
           constantIndex(
               vm::Constant{.type = vm::ValueType::string,
                            .number = 0,
                            .text = unescape(text.substr(1, text.size() - 2))}),
           1);
      return vm::ValueType::string;
    }
    case syntax::TokenKind::colorLiteral: {
      const auto color = check::classifyColor(check::tokenTextOf(*token));
      if (color.cls != check::ColorClass::valid) {
        return fail(emit_errors::MALFORMED_TREE);
      }
      push(vm::Opcode::pushConstant, vm::ValueType::color,
           constantIndex(
               vm::Constant{.type = vm::ValueType::color,
                            .number = static_cast<std::int64_t>(color.rgba),
                            .text = {}}),
           1);
      return vm::ValueType::color;
    }
    default:
      break;
  }
  const auto text = check::tokenTextOf(*token);
  const auto unit =
      static_cast<std::size_t>(check::tokenOf(*token).unitLength());
  if (unit > text.size()) {
    return fail(emit_errors::MALFORMED_TREE);
  }
  const auto split = text.size() - unit;
  const auto number =
      check::classifyNumber(text.substr(0, split), text.substr(split));
  if (number.cls == check::NumberClass::zero) {
    if (context != vm::ValueType::length &&
        context != vm::ValueType::duration) {
      return fail(emit_errors::TYPE_MISMATCH, std::string{text});
    }
    push(vm::Opcode::pushConstant, context,
         constantIndex(vm::Constant{.type = context, .number = 0, .text = {}}),
         1);
    return context;
  }
  if (number.cls == check::NumberClass::length) {
    push(vm::Opcode::pushConstant, vm::ValueType::length,
         constantIndex(vm::Constant{.type = vm::ValueType::length,
                                    .number = number.value,
                                    .text = {}}),
         1);
    return vm::ValueType::length;
  }
  if (number.cls == check::NumberClass::duration) {
    push(vm::Opcode::pushConstant, vm::ValueType::duration,
         constantIndex(vm::Constant{.type = vm::ValueType::duration,
                                    .number = number.value,
                                    .text = {}}),
         1);
    return vm::ValueType::duration;
  }
  return fail(emit_errors::TYPE_MISMATCH, std::string{text});
}

Result<vm::ValueType> Emitter::emitName(std::uint32_t element,
                                        const check::Cursor& node)
{
  auto name = resolvePath(element, node);
  if (!name) {
    return tl::unexpected(name.error());
  }
  if (name->kind == Name::Kind::none) {
    return fail(emit_errors::UNRESOLVED_NAME);
  }
  if (name->kind != Name::Kind::property) {
    return fail(name->kind == Name::Kind::opaque ||
                        name->kind == Name::Kind::importedValue
                    ? emit_errors::OPAQUE_READ
                    : emit_errors::NOT_A_VALUE);
  }
  auto type = valueTypeOf(name->type, vm::ValueType::length);
  if (!type) {
    return tl::unexpected(type.error());
  }
  const auto slot = progSlot(ProgSlotParams{.frame = activeFrame_,
                                            .element = name->element,
                                            .local = name->local});
  push(vm::Opcode::load, *type, programGroup_[slot], 1);
  return *type;
}

Result<vm::ValueType> Emitter::emitUnary(std::uint32_t element,
                                         const check::Cursor& node,
                                         vm::ValueType context)
{
  const auto parts = unaryParts(node);
  if (!parts.op || !parts.operand) {
    return fail(emit_errors::MALFORMED_TREE);
  }
  if (*parts.op == syntax::TokenKind::bang) {
    auto operand =
        emitExpression(element, *parts.operand, vm::ValueType::boolean);
    if (!operand) {
      return tl::unexpected(operand.error());
    }
    if (*operand != vm::ValueType::boolean) {
      return fail(emit_errors::TYPE_MISMATCH);
    }
    push(vm::Opcode::logicalNot, vm::ValueType::boolean, 0, 0);
    return vm::ValueType::boolean;
  }
  auto operandType = typeOf(element, *parts.operand);
  if (!operandType) {
    return tl::unexpected(operandType.error());
  }
  auto type = valueTypeOf(*operandType, context);
  if (!type) {
    return tl::unexpected(type.error());
  }
  auto operand = emitExpression(element, *parts.operand, *type);
  if (!operand) {
    return tl::unexpected(operand.error());
  }
  push(vm::Opcode::negate, *type, 0, 0);
  return *type;
}

Result<vm::ValueType> Emitter::emitBinary(std::uint32_t element,
                                          const check::Cursor& node,
                                          vm::ValueType context)
{
  const auto parts = binaryParts(node);
  if (!parts.op || !parts.left || !parts.right) {
    return fail(emit_errors::MALFORMED_TREE);
  }
  auto leftType = typeOf(element, *parts.left);
  if (!leftType) {
    return tl::unexpected(leftType.error());
  }
  auto rightType = typeOf(element, *parts.right);
  if (!rightType) {
    return tl::unexpected(rightType.error());
  }
  const auto op = *parts.op;
  const auto emitBoth = [&](vm::ValueType operand) -> Result<void> {
    auto left = emitExpression(element, *parts.left, operand);
    if (!left) {
      return tl::unexpected(left.error());
    }
    auto right = emitExpression(element, *parts.right, operand);
    if (!right) {
      return tl::unexpected(right.error());
    }
    if (*left != operand || *right != operand) {
      return fail(emit_errors::TYPE_MISMATCH);
    }
    return {};
  };
  switch (op) {
    case syntax::TokenKind::ampAmp:
    case syntax::TokenKind::pipePipe: {
      if (auto both = emitBoth(vm::ValueType::boolean); !both) {
        return tl::unexpected(both.error());
      }
      push(op == syntax::TokenKind::ampAmp ? vm::Opcode::logicalAnd
                                           : vm::Opcode::logicalOr,
           vm::ValueType::boolean, 0, -1);
      return vm::ValueType::boolean;
    }
    case syntax::TokenKind::equalEqual:
    case syntax::TokenKind::bangEqual: {
      const auto unit = unitOf(*leftType).value_or(
          unitOf(*rightType).value_or(vm::ValueType::length));
      const auto compared =
          leftType->kind == check::TypeKind::boolean  ? vm::ValueType::boolean
          : leftType->kind == check::TypeKind::string ? vm::ValueType::string
          : leftType->kind == check::TypeKind::color  ? vm::ValueType::color
                                                      : unit;
      if (auto both = emitBoth(compared); !both) {
        return tl::unexpected(both.error());
      }
      push(op == syntax::TokenKind::equalEqual ? vm::Opcode::equal
                                               : vm::Opcode::notEqual,
           compared, 0, -1);
      return vm::ValueType::boolean;
    }
    case syntax::TokenKind::less:
    case syntax::TokenKind::lessEqual:
    case syntax::TokenKind::greater:
    case syntax::TokenKind::greaterEqual: {
      const auto unit = unitOf(*leftType).value_or(
          unitOf(*rightType).value_or(vm::ValueType::length));
      if (auto both = emitBoth(unit); !both) {
        return tl::unexpected(both.error());
      }
      const auto opcode =
          op == syntax::TokenKind::less        ? vm::Opcode::less
          : op == syntax::TokenKind::lessEqual ? vm::Opcode::lessEqual
          : op == syntax::TokenKind::greater   ? vm::Opcode::greater
                                               : vm::Opcode::greaterEqual;
      push(opcode, unit, 0, -1);
      return vm::ValueType::boolean;
    }
    default:
      break;
  }
  if (op == syntax::TokenKind::plus &&
      leftType->kind == check::TypeKind::string &&
      rightType->kind == check::TypeKind::string) {
    if (auto both = emitBoth(vm::ValueType::string); !both) {
      return tl::unexpected(both.error());
    }
    push(vm::Opcode::concatenate, vm::ValueType::string, 0, -1);
    return vm::ValueType::string;
  }
  const auto result = arithmeticResult(*leftType, *rightType);
  auto type = valueTypeOf(result, context);
  if (!type) {
    return tl::unexpected(type.error());
  }
  if (auto both = emitBoth(*type); !both) {
    return tl::unexpected(both.error());
  }
  const auto opcode = op == syntax::TokenKind::plus    ? vm::Opcode::add
                      : op == syntax::TokenKind::minus ? vm::Opcode::subtract
                      : op == syntax::TokenKind::star  ? vm::Opcode::multiply
                                                       : vm::Opcode::divide;
  push(opcode, *type, 0, -1);
  return *type;
}

Result<vm::ValueType> Emitter::emitConditional(std::uint32_t element,
                                               const check::Cursor& node,
                                               vm::ValueType context)
{
  const auto parts = conditionalParts(node);
  if (!parts.condition || !parts.thenPart || !parts.elsePart) {
    return fail(emit_errors::MALFORMED_TREE);
  }
  auto thenType = typeOf(element, *parts.thenPart);
  if (!thenType) {
    return tl::unexpected(thenType.error());
  }
  auto elseType = typeOf(element, *parts.elsePart);
  if (!elseType) {
    return tl::unexpected(elseType.error());
  }
  auto type = valueTypeOf(branchResult(*thenType, *elseType), context);
  if (!type) {
    return tl::unexpected(type.error());
  }
  auto condition =
      emitExpression(element, *parts.condition, vm::ValueType::boolean);
  if (!condition) {
    return tl::unexpected(condition.error());
  }
  if (*condition != vm::ValueType::boolean) {
    return fail(emit_errors::TYPE_MISMATCH);
  }
  push(vm::Opcode::jumpIfFalse, vm::ValueType::boolean, 0, -1);
  const auto toElse = here() - 1;
  const auto base = depth_;
  auto thenValue = emitExpression(element, *parts.thenPart, *type);
  if (!thenValue) {
    return tl::unexpected(thenValue.error());
  }
  push(vm::Opcode::jump, vm::ValueType::boolean, 0, 0);
  const auto toEnd = here() - 1;
  patch(toElse, here());
  depth_ = base;
  auto elseValue = emitExpression(element, *parts.elsePart, *type);
  if (!elseValue) {
    return tl::unexpected(elseValue.error());
  }
  if (*elseValue != *type) {
    return fail(emit_errors::TYPE_MISMATCH);
  }
  patch(toEnd, here());
  return *type;
}
}
