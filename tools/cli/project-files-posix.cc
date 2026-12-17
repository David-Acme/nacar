#include "cli/cli-errors.hxx"
#include "cli/project-files.hxx"

#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <system_error>

namespace nacar::cli
{
Result<void> checkRegularFile(const std::filesystem::path& path)
{
  auto error = std::error_code{};
  const auto entry = std::filesystem::status(path, error);
  if (error == std::errc::no_such_file_or_directory ||
      error == std::errc::not_a_directory ||
      entry.type() == std::filesystem::file_type::not_found) {
    return fail(cli_errors::MISSING_FILE, path.string());
  }
  if (error) {
    return fail(cli_errors::UNREADABLE_FILE,
                path.string() + ": " + error.message());
  }
  if (entry.type() != std::filesystem::file_type::regular) {
    return fail(cli_errors::NOT_REGULAR_FILE, path.string());
  }
  return {};
}
}
