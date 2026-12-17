#include "cli/project-files.hxx"

#include <filesystem>
#include <system_error>

namespace nacar::cli
{
PathStatus classifyPath(const std::filesystem::path& path)
{
  auto error = std::error_code{};
  const auto entry = std::filesystem::status(path, error);
  if (error == std::errc::no_such_file_or_directory ||
      error == std::errc::not_a_directory ||
      entry.type() == std::filesystem::file_type::not_found) {
    return {.kind = PathKind::missing, .detail = {}};
  }
  if (error) {
    return {.kind = PathKind::unreadable, .detail = error.message()};
  }
  if (entry.type() == std::filesystem::file_type::directory) {
    return {.kind = PathKind::directory, .detail = {}};
  }
  if (entry.type() == std::filesystem::file_type::regular) {
    return {.kind = PathKind::regular, .detail = {}};
  }
  return {.kind = PathKind::notRegular, .detail = {}};
}

bool isLinkReparsePoint(const std::filesystem::path& path)
{
  auto error = std::error_code{};
  return std::filesystem::is_symlink(path, error);
}
}
