#include "cli/check-command.hxx"

#include "cli/cli-errors.hxx"
#include "cli/console.hxx"
#include "cli/manifest.hxx"

#include <array>
#include <cstddef>
#include <filesystem>
#include <fmt/base.h>
#include <fstream>
#include <ios>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tl/expected.hpp>

namespace nacar::cli
{
namespace
{
constexpr int EXIT_VALID = 0;
constexpr int EXIT_INVALID = 1;
constexpr int EXIT_USAGE = 2;
constexpr std::string_view MANIFEST_NAME = "nacar.toml";
constexpr std::string_view CURRENT_DIRECTORY = ".";
constexpr std::size_t MAX_ARGUMENTS = 2;
constexpr std::size_t CHUNK_BYTES = 4096;

Result<std::filesystem::path> resolveManifest(std::string_view argument)
{
  auto path = std::filesystem::path{argument};
  auto error = std::error_code{};
  if (std::filesystem::is_directory(path, error)) {
    path /= MANIFEST_NAME;
  }
  error.clear();
  if (!std::filesystem::exists(path, error) || error) {
    return fail(cli_errors::MISSING_FILE, path.string());
  }
  error.clear();
  if (!std::filesystem::is_regular_file(path, error) || error) {
    return fail(cli_errors::NOT_REGULAR_FILE, path.string());
  }
  return path;
}

Result<std::string> readManifest(const std::filesystem::path& path)
{
  auto error = std::error_code{};
  const auto size = std::filesystem::file_size(path, error);
  if (error) {
    return fail(cli_errors::UNREADABLE_FILE, path.string());
  }
  if (size > MAX_MANIFEST_BYTES) {
    return fail(cli_errors::MANIFEST_TOO_LARGE, path.string());
  }
  auto file = std::ifstream{path, std::ios::binary};
  if (!file) {
    return fail(cli_errors::UNREADABLE_FILE, path.string());
  }
  auto text = std::string{};
  auto chunk = std::array<char, CHUNK_BYTES>{};
  while (true) {
    file.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    text.append(chunk.data(), static_cast<std::size_t>(file.gcount()));
    if (text.size() > MAX_MANIFEST_BYTES) {
      return fail(cli_errors::MANIFEST_TOO_LARGE, path.string());
    }
    if (!file) {
      break;
    }
  }
  if (file.bad()) {
    return fail(cli_errors::UNREADABLE_FILE, path.string());
  }
  return text;
}

void printIssues(const std::filesystem::path& file,
                 const ManifestIssues& issues, const Console& console)
{
  for (const auto& issue : issues) {
    if (issue.line == 0) {
      fmt::print(console.out, "{}: ", file.string());
    }
    else {
      fmt::print(console.out, "{}:{}:{}: ", file.string(), issue.line,
                 issue.column);
    }
    if (!issue.path.empty()) {
      fmt::print(console.out, "{}: ", issue.path);
    }
    fmt::print(console.out, "{} [{}]\n", issue.definition->message,
               issue.definition->code);
  }
}
}

int runCheck(std::span<const std::string_view> arguments,
             const Console& console)
{
  if (arguments.size() > MAX_ARGUMENTS) {
    printError(console, Error{.definition = &cli_errors::USAGE,
                              .detail = "check [path]",
                              .fields = {}});
    return EXIT_USAGE;
  }
  const auto argument =
      arguments.size() == MAX_ARGUMENTS ? arguments[1] : CURRENT_DIRECTORY;
  const auto path = resolveManifest(argument);
  if (!path) {
    printError(console, path.error());
    return EXIT_USAGE;
  }
  const auto text = readManifest(*path);
  if (!text) {
    printError(console, text.error());
    return EXIT_USAGE;
  }
  const auto manifest = parseManifest(*text);
  if (!manifest) {
    printIssues(*path, manifest.error(), console);
    return EXIT_INVALID;
  }
  return EXIT_VALID;
}
}
