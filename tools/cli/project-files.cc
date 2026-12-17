#include "cli/project-files.hxx"

#include "cli/check-command.hxx"
#include "cli/cli-errors.hxx"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace nacar::cli
{
namespace
{
constexpr std::string_view SOURCE_DIRECTORY = "src";
constexpr std::string_view SOURCE_EXTENSION = ".nac";
constexpr auto REPARSE_POINT_ATTRIBUTE = std::uint32_t{0x400};
constexpr auto REPARSE_TAG_NAME_SURROGATE = std::uint32_t{0x20000000};
}

bool isLinkReparseTag(std::uint32_t attributes, std::uint32_t reparseTag)
{
  return (attributes & REPARSE_POINT_ATTRIBUTE) != 0 &&
         (reparseTag & REPARSE_TAG_NAME_SURROGATE) != 0;
}

Result<void> requireRegularFile(const std::filesystem::path& path,
                                const PathStatus& status)
{
  if (status.kind == PathKind::missing) {
    return fail(cli_errors::MISSING_FILE, path.string());
  }
  if (status.kind == PathKind::unreadable) {
    return fail(cli_errors::UNREADABLE_FILE,
                path.string() + ": " + status.detail);
  }
  if (status.kind != PathKind::regular) {
    return fail(cli_errors::NOT_REGULAR_FILE, path.string());
  }
  return {};
}

Result<void> checkRegularFile(const std::filesystem::path& path)
{
  return requireRegularFile(path, classifyPath(path));
}

Result<std::vector<SourceFile>>
findSources(const std::filesystem::path& projectRoot)
{
  const auto sourceRoot = projectRoot / SOURCE_DIRECTORY;
  auto error = std::error_code{};
  const auto present = std::filesystem::exists(sourceRoot, error);
  if (error) {
    return fail(cli_errors::UNREADABLE_DIRECTORY, sourceRoot.string());
  }
  if (!present) {
    return std::vector<SourceFile>{};
  }
  auto entries =
      std::filesystem::recursive_directory_iterator{sourceRoot, error};
  if (error) {
    return fail(cli_errors::UNREADABLE_DIRECTORY, sourceRoot.string());
  }
  const auto end = std::filesystem::recursive_directory_iterator{};
  auto sources = std::vector<SourceFile>{};
  while (entries != end) {
    const auto path = entries->path();
    if (isLinkReparsePoint(path)) {
      entries.disable_recursion_pending();
    }
    if (path.extension() == SOURCE_EXTENSION) {
      error.clear();
      if (!entries->is_regular_file(error) && !error) {
        return fail(cli_errors::NOT_REGULAR_FILE, path.string());
      }
      if (error) {
        return fail(cli_errors::UNREADABLE_FILE, path.string());
      }
      if (sources.size() == MAX_SOURCE_FILES) {
        return fail(cli_errors::TOO_MANY_SOURCES, sourceRoot.string());
      }
      sources.push_back(
          SourceFile{.name =
                         std::string{SOURCE_DIRECTORY} + "/" +
                         path.lexically_relative(sourceRoot).generic_string(),
                     .path = path});
    }
    error.clear();
    entries.increment(error);
    if (error) {
      return fail(cli_errors::UNREADABLE_DIRECTORY, sourceRoot.string());
    }
  }
  std::ranges::sort(sources, std::ranges::less{}, &SourceFile::name);
  return sources;
}

Result<std::string> readSource(const std::filesystem::path& path)
{
  auto file = std::ifstream{path, std::ios::binary};
  if (!file) {
    return fail(cli_errors::UNREADABLE_FILE, path.string());
  }
  auto text = readBoundedText(file, MAX_SOURCE_FILE_BYTES,
                              cli_errors::SOURCE_TOO_LARGE);
  if (!text) {
    return fail(*text.error().definition, path.string());
  }
  return *text;
}
}
