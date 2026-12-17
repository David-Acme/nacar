#pragma once

#include "compiler/syntax/lexer.hxx"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace nacar::cli
{
inline constexpr std::size_t MAX_SOURCE_FILES = 1024;
inline constexpr std::uintmax_t MAX_SOURCE_FILE_BYTES =
    syntax::MAX_SOURCE_BYTES;

struct SourceFile
{
  std::string name;
  std::filesystem::path path;
};

enum class PathKind : std::uint8_t
{
  missing,
  directory,
  regular,
  notRegular,
  unreadable,
};

struct PathStatus
{
  PathKind kind;
  std::string detail;
};

PathStatus classifyPath(const std::filesystem::path& path);
bool isLinkReparseTag(std::uint32_t attributes, std::uint32_t reparseTag);
bool isLinkReparsePoint(const std::filesystem::path& path);
Result<void> requireRegularFile(const std::filesystem::path& path,
                                const PathStatus& status);
Result<void> checkRegularFile(const std::filesystem::path& path);
Result<std::vector<SourceFile>>
findSources(const std::filesystem::path& projectRoot);
Result<std::string> readSource(const std::filesystem::path& path);
}
