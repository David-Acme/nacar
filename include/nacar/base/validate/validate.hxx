#pragma once

#include <concepts>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/validate/rules.hxx>
#include <nacar/base/validate/validate-errors.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <tuple>
#include <utility>
#include <vector>

namespace nacar
{
namespace validate_detail
{
template <typename Member, typename Rule>
const ErrorDefinition* applyRule(const Rule& rule, const Member& member)
{
  if constexpr (std::same_as<Member, typename OptionalInner<Member>::type>) {
    return rule.check(member);
  }
  else {
    return member.has_value() ? rule.check(*member) : nullptr;
  }
}

struct FailureSpec
{
  std::vector<FieldError>& errors;
  std::string_view name;
  const ErrorDefinition* rule;
};

inline void appendFailure(FailureSpec spec)
{
  if (spec.rule != nullptr) {
    spec.errors.push_back(
        FieldError{.field = std::string{spec.name}, .rule = spec.rule});
  }
}
}

template <typename T, typename Member>
struct FieldSpec
{
  std::string_view name;
  Member T::* member;
};

template <typename T, typename Member, typename... Rules>
struct Field
{
  using Owner = T;

  std::string_view name;
  Member T::* member;
  std::tuple<Rules...> rules;

  void collect(const T& value, std::vector<FieldError>& errors) const
  {
    std::apply(
        [&](const Rules&... rule) {
          (validate_detail::appendFailure(validate_detail::FailureSpec{
               .errors = errors,
               .name = name,
               .rule = validate_detail::applyRule(rule, value.*member)}),
           ...);
        },
        rules);
  }
};

template <typename T, typename Member, typename... Rules>
  requires ValidatableMember<Member> &&
           (RuleFor<Rules, typename OptionalInner<Member>::type> && ...)
constexpr Field<T, Member, Rules...> field(FieldSpec<T, Member> spec,
                                           Rules... rules)
{
  return {.name = spec.name,
          .member = spec.member,
          .rules = std::tuple<Rules...>{std::move(rules)...}};
}

template <typename T, typename... Fields>
  requires(std::same_as<typename Fields::Owner, T> && ...)
Result<T> validate(T value, Fields... fields)
{
  auto errors = std::vector<FieldError>{};
  (fields.collect(value, errors), ...);
  if (errors.empty()) {
    return value;
  }
  return tl::unexpected<Error>{
      Error{.definition = &validate_errors::INVALID_FIELDS,
            .detail = {},
            .fields = std::move(errors)}};
}
}
