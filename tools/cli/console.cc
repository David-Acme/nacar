#include "cli/console.hxx"

#include <fmt/base.h>
#include <nacar/base/error/error-definition.hxx>

namespace nacar::cli
{
void printError(const Console& console, const Error& error)
{
  fmt::print(console.err, "nacar: {} [{}]: {}\n", error.definition->message,
             error.definition->code, error.detail);
}
}
