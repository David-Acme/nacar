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
concept RuleFor = (StringValue<Value> || ArithmeticValue<Value>) &&
                  requires(const Rule& rule, const Value& value) {
                    {
                      rule.check(value)
                    } -> std::same_as<const ErrorDefinition*>;
                  };

struct NotEmptyRule
{
  const ErrorDefinition* check(std::string_view value) const;
};

struct NotBlankRule
{
  const ErrorDefinition* check(std::string_view value) const;
};

struct MinLengthRule
{
  std::size_t minimum;

  const ErrorDefinition* check(std::string_view value) const;
};

struct MaxLengthRule
{
  std::size_t maximum;

  const ErrorDefinition* check(std::string_view value) const;
};

struct LengthRule
{
  std::size_t expected;

  const ErrorDefinition* check(std::string_view value) const;
};

struct EmailRule
{
  const ErrorDefinition* check(std::string_view value) const;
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
