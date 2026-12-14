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
};

struct FieldError
{
  std::string_view field;
  const ErrorDefinition* rule = nullptr;
};

struct Error
{
  const ErrorDefinition* definition = nullptr;
  std::string detail;
  std::vector<FieldError> fields;
};

constexpr bool is(const Error& error,
                  const ErrorDefinition& definition) noexcept
{
  return error.definition == &definition;
}
}
