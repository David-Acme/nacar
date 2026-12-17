#include "cli/check-command.hxx"

#include "cli/cli-errors.hxx"
#include "cli/console.hxx"
#include "cli/diagnostic.hxx"
#include "cli/manifest.hxx"
#include "cli/project-files.hxx"
#include "cli/source-diagnostics.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fmt/base.h>
#include <fstream>
#include <ios>
#include <istream>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::cli
{
namespace
{
constexpr int EXIT_VALID = 0;
constexpr int EXIT_INVALID = 1;
constexpr int EXIT_USAGE = 2;
constexpr std::string_view MANIFEST_NAME = "nacar.toml";
constexpr std::string_view CURRENT_DIRECTORY = ".";
constexpr std::string_view USAGE_DETAIL = "check [path] [--format=text|json]";
constexpr std::string_view FORMAT_OPTION = "--format=";
constexpr std::string_view JSON_FORMAT = "json";
constexpr std::string_view TEXT_FORMAT = "text";
constexpr std::size_t CHUNK_BYTES = 4096;

struct CheckArguments
{
  std::string_view path = CURRENT_DIRECTORY;
  bool json = false;
};

Result<CheckArguments>
parseArguments(std::span<const std::string_view> arguments)
{
  auto parsed = CheckArguments{};
  auto pathSeen = false;
  auto formatSeen = false;
  for (const auto argument : arguments.subspan(1)) {
    if (argument.starts_with(FORMAT_OPTION)) {
      const auto value = argument.substr(FORMAT_OPTION.size());
      if (formatSeen || (value != JSON_FORMAT && value != TEXT_FORMAT)) {
        return fail(cli_errors::USAGE, std::string{USAGE_DETAIL});
      }
      formatSeen = true;
      parsed.json = value == JSON_FORMAT;
    }
    else if (argument.starts_with('-') || pathSeen) {
      return fail(cli_errors::USAGE, std::string{USAGE_DETAIL});
    }
    else {
      pathSeen = true;
      parsed.path = argument;
    }
  }
  return parsed;
}

Result<std::filesystem::path> resolveManifest(std::string_view argument)
{
  auto path = std::filesystem::path{argument};
  auto status = classifyPath(path);
  if (status.kind == PathKind::directory) {
    path /= MANIFEST_NAME;
    status = classifyPath(path);
  }
  if (auto checked = requireRegularFile(path, status); !checked) {
    return tl::unexpected(checked.error());
  }
  return path;
}

Result<std::string> readManifest(const std::filesystem::path& path)
{
  auto file = std::ifstream{path, std::ios::binary};
  if (!file) {
    return fail(cli_errors::UNREADABLE_FILE, path.string());
  }
  auto text = readBoundedText(file, MAX_MANIFEST_BYTES);
  if (!text) {
    return fail(*text.error().definition, path.string());
  }
  return *text;
}

std::filesystem::path projectRoot(const std::filesystem::path& manifest)
{
  return manifest.has_parent_path() ? manifest.parent_path()
                                    : std::filesystem::path{CURRENT_DIRECTORY};
}

std::vector<Diagnostic> manifestDiagnostics(const std::filesystem::path& file,
                                            const ManifestIssues& issues)
{
  auto diagnostics = std::vector<Diagnostic>{};
  diagnostics.reserve(issues.size());
  for (const auto& issue : issues) {
    diagnostics.push_back(Diagnostic{.file = file.string(),
                                     .path = issue.path,
                                     .line = issue.line,
                                     .column = issue.column,
                                     .endLine = 0,
                                     .endColumn = 0,
                                     .definition = issue.definition,
                                     .detail = {}});
  }
  return diagnostics;
}

Result<std::vector<Diagnostic>> diagnoseSource(const SourceFile& source)
{
  const auto text = readSource(source.path);
  if (!text) {
    return tl::unexpected(text.error());
  }
  const auto analysis = analyzeSource(source.name, *text);
  if (!analysis) {
    return tl::unexpected(analysis.error());
  }
  return sourceDiagnostics(source.name, *text, *analysis);
}
}

Result<std::string> readBoundedText(std::istream& input, std::uintmax_t limit,
                                    const ErrorDefinition& tooLarge)
{
  auto text = std::string{};
  auto chunk = std::array<char, CHUNK_BYTES>{};
  while (input) {
    input.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    text.append(chunk.data(), static_cast<std::size_t>(input.gcount()));
    if (text.size() > limit) {
      return fail(tooLarge);
    }
  }
  if (input.bad()) {
    return fail(cli_errors::UNREADABLE_FILE);
  }
  return text;
}

int runCheck(std::span<const std::string_view> arguments,
             const Console& console)
{
  const auto parsed = parseArguments(arguments);
  if (!parsed) {
    printError(console, parsed.error());
    return EXIT_USAGE;
  }
  const auto path = resolveManifest(parsed->path);
  if (!path) {
    printError(console, path.error());
    return EXIT_USAGE;
  }
  const auto text = readManifest(*path);
  if (!text) {
    printError(console, text.error());
    return EXIT_USAGE;
  }
  auto diagnostics = std::vector<Diagnostic>{};
  if (const auto manifest = parseManifest(*text); !manifest) {
    diagnostics = manifestDiagnostics(*path, manifest.error());
  }
  const auto sources = findSources(projectRoot(*path));
  if (!sources) {
    printError(console, sources.error());
    return EXIT_USAGE;
  }
  for (const auto& source : *sources) {
    auto found = diagnoseSource(source);
    if (!found) {
      printError(console, found.error());
      return EXIT_USAGE;
    }
    for (auto& diagnostic : *found) {
      diagnostics.push_back(std::move(diagnostic));
    }
  }
  if (parsed->json) {
    const auto json = diagnosticsJson(diagnostics);
    if (!json) {
      printError(console, json.error());
      return EXIT_USAGE;
    }
    fmt::print(console.out, "{}\n", *json);
  }
  else {
    printDiagnostics(console.out, diagnostics);
  }
  return diagnostics.empty() ? EXIT_VALID : EXIT_INVALID;
}
}
