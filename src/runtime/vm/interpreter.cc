#include "runtime/vm/interpreter.hxx"

#include "runtime/reactive/cell.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/slot-store.hxx"

#include <cstddef>
#include <cstdint>
#include <limits>

namespace nacar::vm
{
namespace
{
constexpr auto INSTRUCTION_BYTES = std::uint32_t{8};
constexpr auto LARGEST = std::numeric_limits<std::int64_t>::max();
constexpr auto SMALLEST = std::numeric_limits<std::int64_t>::min();
constexpr auto POSITIVE_LIMIT = static_cast<std::uint64_t>(LARGEST);

std::int64_t saturatingAdd(std::int64_t left, std::int64_t right)
{
  if (right > 0 && left > LARGEST - right) {
    return LARGEST;
  }
  if (right < 0 && left < SMALLEST - right) {
    return SMALLEST;
  }
  return left + right;
}

std::int64_t saturatingSubtract(std::int64_t left, std::int64_t right)
{
  if (right < 0 && left > LARGEST + right) {
    return LARGEST;
  }
  if (right > 0 && left < SMALLEST + right) {
    return SMALLEST;
  }
  return left - right;
}

std::uint64_t magnitudeOf(std::int64_t value)
{
  return value < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(value)
                   : static_cast<std::uint64_t>(value);
}

std::int64_t signedProduct(bool negative, std::uint64_t magnitude)
{
  if (negative) {
    if (magnitude > POSITIVE_LIMIT) {
      return SMALLEST;
    }
    return -static_cast<std::int64_t>(magnitude);
  }
  if (magnitude > POSITIVE_LIMIT) {
    return LARGEST;
  }
  return static_cast<std::int64_t>(magnitude);
}

std::int64_t saturatingMultiply(std::int64_t left, std::int64_t right)
{
  const auto leftMagnitude = magnitudeOf(left);
  const auto rightMagnitude = magnitudeOf(right);
  const auto negative = (left < 0) != (right < 0);
  if (leftMagnitude != 0 &&
      rightMagnitude >
          std::numeric_limits<std::uint64_t>::max() / leftMagnitude) {
    return negative ? SMALLEST : LARGEST;
  }
  return signedProduct(negative, leftMagnitude * rightMagnitude);
}

std::int64_t truncatingDivide(std::int64_t left, std::int64_t right)
{
  if (right == 0) {
    return 0;
  }
  if (left == SMALLEST && right == -1) {
    return LARGEST;
  }
  return left / right;
}

std::int64_t negateSaturating(std::int64_t value)
{
  return value == SMALLEST ? LARGEST : -value;
}
}

Interpreter::Interpreter(const Program& program, SlotStore& slots)
    : program_{program}, slots_{slots}, stack_(MAX_STACK_DEPTH)
{
}

bool Interpreter::evaluate(reactive::BindingIndex binding)
{
  const auto& spec = program_.bindings[binding];
  const auto end = spec.codeBegin + spec.codeCount;
  auto depth = std::size_t{0};
  auto next = spec.codeBegin;
  while (next < end) {
    const auto& instruction = program_.code[next];
    auto following = next + 1;
    switch (instruction.opcode) {
      case Opcode::pushConstant: {
        const auto& constant = program_.constants[instruction.operand];
        auto& top = stack_[depth++];
        top.number = constant.number;
        top.text = constant.text;
        break;
      }
      case Opcode::load: {
        auto& top = stack_[depth++];
        if (instruction.type == ValueType::string) {
          top.text = slots_.text(instruction.operand);
        }
        else {
          top.number = slots_.number(instruction.operand);
        }
        break;
      }
      case Opcode::add:
        --depth;
        stack_[depth - 1].number =
            saturatingAdd(stack_[depth - 1].number, stack_[depth].number);
        break;
      case Opcode::subtract:
        --depth;
        stack_[depth - 1].number =
            saturatingSubtract(stack_[depth - 1].number, stack_[depth].number);
        break;
      case Opcode::multiply:
        --depth;
        stack_[depth - 1].number =
            saturatingMultiply(stack_[depth - 1].number, stack_[depth].number);
        break;
      case Opcode::divide:
        --depth;
        stack_[depth - 1].number =
            truncatingDivide(stack_[depth - 1].number, stack_[depth].number);
        break;
      case Opcode::negate:
        stack_[depth - 1].number = negateSaturating(stack_[depth - 1].number);
        break;
      case Opcode::equal:
      case Opcode::notEqual: {
        --depth;
        const auto same =
            instruction.type == ValueType::string
                ? stack_[depth - 1].text == stack_[depth].text
                : stack_[depth - 1].number == stack_[depth].number;
        stack_[depth - 1].number =
            (same == (instruction.opcode == Opcode::equal)) ? 1 : 0;
        break;
      }
      case Opcode::less:
        --depth;
        stack_[depth - 1].number =
            stack_[depth - 1].number < stack_[depth].number ? 1 : 0;
        break;
      case Opcode::lessEqual:
        --depth;
        stack_[depth - 1].number =
            stack_[depth - 1].number <= stack_[depth].number ? 1 : 0;
        break;
      case Opcode::greater:
        --depth;
        stack_[depth - 1].number =
            stack_[depth - 1].number > stack_[depth].number ? 1 : 0;
        break;
      case Opcode::greaterEqual:
        --depth;
        stack_[depth - 1].number =
            stack_[depth - 1].number >= stack_[depth].number ? 1 : 0;
        break;
      case Opcode::logicalNot:
        stack_[depth - 1].number = stack_[depth - 1].number == 0 ? 1 : 0;
        break;
      case Opcode::logicalAnd:
        --depth;
        stack_[depth - 1].number =
            (stack_[depth - 1].number != 0 && stack_[depth].number != 0) ? 1
                                                                         : 0;
        break;
      case Opcode::logicalOr:
        --depth;
        stack_[depth - 1].number =
            (stack_[depth - 1].number != 0 || stack_[depth].number != 0) ? 1
                                                                         : 0;
        break;
      case Opcode::concatenate:
        --depth;
        stack_[depth - 1].text += stack_[depth].text;
        break;
      case Opcode::jump:
        following = instruction.operand / INSTRUCTION_BYTES;
        break;
      case Opcode::jumpIfFalse:
        --depth;
        if (stack_[depth].number == 0) {
          following = instruction.operand / INSTRUCTION_BYTES;
        }
        break;
    }
    next = following;
  }

  const auto target = spec.target;
  const auto& result = stack_[0];
  if (slots_.type(target) == ValueType::string) {
    if (slots_.text(target) == result.text) {
      return false;
    }
    slots_.setText(target, result.text);
    return true;
  }
  if (slots_.number(target) == result.number) {
    return false;
  }
  slots_.setNumber(target, result.number);
  return true;
}
}
