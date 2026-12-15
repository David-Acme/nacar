#pragma once

#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

namespace nacar::test_support
{
class ScratchDirectory
{
public:
  ScratchDirectory();
  ~ScratchDirectory();
  ScratchDirectory(const ScratchDirectory&) = delete;
  ScratchDirectory& operator=(const ScratchDirectory&) = delete;
  ScratchDirectory(ScratchDirectory&&) = delete;
  ScratchDirectory& operator=(ScratchDirectory&&) = delete;

  const std::filesystem::path& path() const;

private:
  std::filesystem::path path_;
};

class RestoredPermissions
{
public:
  explicit RestoredPermissions(std::filesystem::path path);
  ~RestoredPermissions();
  RestoredPermissions(const RestoredPermissions&) = delete;
  RestoredPermissions& operator=(const RestoredPermissions&) = delete;
  RestoredPermissions(RestoredPermissions&&) = delete;
  RestoredPermissions& operator=(RestoredPermissions&&) = delete;

private:
  std::filesystem::path path_;
};

void writeFile(const std::filesystem::path& file, std::string_view contents);
std::vector<std::uint8_t> toBytes(std::string_view text);
}
