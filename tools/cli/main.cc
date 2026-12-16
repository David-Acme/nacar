#include "cli/cli.hxx"
#include "cli/console.hxx"

#include <cstddef>
#include <cstdio>
#include <span>
#include <string_view>
#include <vector>

int main(int argc, char* const* argv)
{
  const auto raw = std::span{argv, static_cast<std::size_t>(argc)};
  auto arguments = std::vector<std::string_view>{};
  arguments.reserve(raw.size());
  for (const auto* argument : raw.subspan(1)) {
    arguments.emplace_back(argument);
  }
  return nacar::cli::run(arguments,
                         nacar::cli::Console{.out = stdout, .err = stderr});
}
