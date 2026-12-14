#pragma once

#include <concepts>
#include <cstddef>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/validate/validate-errors.hxx>
#include <optional>
#include <string>
#include <string_view>

namespace nacar
{
template <typename Value>
concept StringValue =
    std::same_as<Value, std::string> || std::same_as<Value, std::string_view>;

template <typename Value>
concept ArithmeticValue = std::integral<Value> || std::floating_point<Value>;

template <typename Value>
concept RangeValue = ArithmeticValue<Value> && !std::same_as<Value, bool>;

template <typename Member>
struct OptionalInner
{
  using type = Member;
};

template <typename Member>
struct OptionalInner<std::optional<Member>>
{
  using type = Member;
};

template <typename Member>
concept ValidatableMember =
    StringValue<typename OptionalInner<Member>::type> ||
    ArithmeticValue<typename OptionalInner<Member>::type>;

template <typename Rule, typename Value>
concept RuleFor = requires(const Rule& rule, const Value& value) {
  { rule.check(value) } -> std::same_as<const ErrorDefinition*>;
};

namespace validate_detail
{
std::size_t codePointCount(std::string_view text);
bool isBlankText(std::string_view text);
bool isValidEmail(std::string_view text);
}

struct NotEmptyRule
{
  template <StringValue Value>
  const ErrorDefinition* check(const Value& value) const
  {
    return value.empty() ? &validate_errors::EMPTY : nullptr;
  }
};

struct NotBlankRule
{
  template <StringValue Value>
  const ErrorDefinition* check(const Value& value) const
  {
    return validate_detail::isBlankText(value) ? &validate_errors::BLANK
                                               : nullptr;
  }
};

struct MinLengthRule
{
  std::size_t minimum;

  template <StringValue Value>
  const ErrorDefinition* check(const Value& value) const
  {
    return validate_detail::codePointCount(value) < minimum
               ? &validate_errors::TOO_SHORT
               : nullptr;
  }
};

struct MaxLengthRule
{
  std::size_t maximum;

  template <StringValue Value>
  const ErrorDefinition* check(const Value& value) const
  {
    return validate_detail::codePointCount(value) > maximum
               ? &validate_errors::TOO_LONG
               : nullptr;
  }
};

struct LengthRule
{
  std::size_t expected;

  template <StringValue Value>
  const ErrorDefinition* check(const Value& value) const
  {
    return validate_detail::codePointCount(value) != expected
               ? &validate_errors::WRONG_LENGTH
               : nullptr;
  }
};

struct EmailRule
{
  template <StringValue Value>
  const ErrorDefinition* check(const Value& value) const
  {
    return validate_detail::isValidEmail(value)
               ? nullptr
               : &validate_errors::INVALID_EMAIL;
  }
};

template <RangeValue Number>
struct RangeRule
{
  Number minimum;
  Number maximum;

  template <std::same_as<Number> Value>
  const ErrorDefinition* check(const Value& value) const
  {
    return value >= minimum && value <= maximum
               ? nullptr
               : &validate_errors::OUT_OF_RANGE;
  }
};

constexpr NotEmptyRule notEmpty()
{
  return {};
}

constexpr NotBlankRule notBlank()
{
  return {};
}

constexpr MinLengthRule minLength(std::size_t minimum)
{
  return {.minimum = minimum};
}

constexpr MaxLengthRule maxLength(std::size_t maximum)
{
  return {.maximum = maximum};
}

constexpr LengthRule length(std::size_t expected)
{
  return {.expected = expected};
}

constexpr EmailRule email()
{
  return {};
}

template <RangeValue Number>
constexpr RangeRule<Number> range(Number minimum, Number maximum)
{
  return {.minimum = minimum, .maximum = maximum};
}
}
