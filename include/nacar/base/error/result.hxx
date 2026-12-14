#pragma once

#include <nacar/base/error/error-definition.hxx>
#include <string>
#include <tl/expected.hpp>
#include <utility>

namespace nacar
{
template <typename T>
using Result = tl::expected<T, Error>;

inline tl::unexpected<Error> fail(const ErrorDefinition& definition,
                                  std::string detail = {})
{
  return tl::unexpected<Error>{Error{.definition = &definition,
                                     .detail = std::move(detail),
                                     .fields = {}}};
}
}
