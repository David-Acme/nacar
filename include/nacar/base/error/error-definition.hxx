#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace nacar
{
struct ErrorDefinition
{
  std::string_view code;
  std::string_view message;

  friend bool operator==(const ErrorDefinition&,
                         const ErrorDefinition&) = default;
};

struct FieldError
{
  std::string field;
  const ErrorDefinition* rule = nullptr;

  friend bool operator==(const FieldError&, const FieldError&) = default;
};

struct Error
{
  const ErrorDefinition* definition = nullptr;
  std::string detail;
  std::vector<FieldError> fields;

  friend bool operator==(const Error&, const Error&) = default;
};

constexpr bool is(const Error& error,
                  const ErrorDefinition& definition) noexcept
{
  return error.definition == &definition;
}
}
