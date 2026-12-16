#include "cli/cli.hxx"

#include "cli/check-command.hxx"
#include "cli/cli-errors.hxx"
#include "cli/console.hxx"

#include <array>
#include <cstddef>
#include <cstdio>
#include <fmt/base.h>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <string>
#include <string_view>

namespace nacar::cli
{
namespace
{
constexpr int EXIT_CLEAN = 0;
constexpr int EXIT_USAGE = 2;
constexpr std::size_t NO_EXTRA_ARGUMENTS = 1;

using CommandRun = int (*)(std::span<const std::string_view>, const Console&);

struct Command
{
  std::string_view name;
  std::string_view usage;
  std::string_view summary;
  CommandRun run;
};

constexpr auto COMMANDS = std::array{
    Command{.name = "check",
            .usage = "check [path]",
            .summary = "validate nacar.toml in a file or in a directory",
            .run = runCheck},
};

int usageError(const Console& console, std::string_view detail)
{
  printError(console, Error{.definition = &cli_errors::USAGE,
                            .detail = std::string{detail},
                            .fields = {}});
  return EXIT_USAGE;
}

void printHelp(std::FILE* out)
{
  fmt::print(out, "usage: nacar <command> [arguments]\n\ncommands:\n");
  for (const auto& command : COMMANDS) {
    fmt::print(out, "  {:<16}{}\n", command.usage, command.summary);
  }
  fmt::print(out, "\noptions:\n  {:<16}{}\n  {:<16}{}\n", "--version",
             "print the nacar version", "--help, help", "print this help");
  fmt::print(out, "\nexit codes: 0 success or valid manifest, 1 invalid "
                  "manifest, 2 usage error\n");
}
}

std::string versionText()
{
  return std::to_string(NACAR_VERSION_MAJOR) + "." +
         std::to_string(NACAR_VERSION_MINOR) + "." +
         std::to_string(NACAR_VERSION_PATCH);
}

int run(std::span<const std::string_view> arguments, const Console& console)
{
  if (arguments.empty()) {
    printHelp(console.err);
    return EXIT_USAGE;
  }
  const auto name = arguments.front();
  if (name == "--help" || name == "help") {
    if (arguments.size() != NO_EXTRA_ARGUMENTS) {
      return usageError(console, "--help takes no arguments");
    }
    printHelp(console.out);
    return EXIT_CLEAN;
  }
  if (name == "--version") {
    if (arguments.size() != NO_EXTRA_ARGUMENTS) {
      return usageError(console, "--version takes no arguments");
    }
    fmt::print(console.out, "nacar {}\n", versionText());
    return EXIT_CLEAN;
  }
  for (const auto& command : COMMANDS) {
    if (command.name == name) {
      return command.run(arguments, console);
    }
  }
  printError(console, Error{.definition = &cli_errors::UNKNOWN_COMMAND,
                            .detail = std::string{name},
                            .fields = {}});
  return EXIT_USAGE;
}
}
