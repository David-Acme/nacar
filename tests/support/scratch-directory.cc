#include "scratch-directory.hxx"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace nacar::test_support
{
namespace
{
constexpr std::size_t RANDOM_DIGITS = 16;
constexpr std::uint32_t HEX_MASK = 0xF;
constexpr std::string_view HEX_DIGITS = "0123456789abcdef";

std::string randomSuffix()
{
  auto generator = std::random_device{};
  auto suffix = std::string{};
  for (auto digit = std::size_t{0}; digit < RANDOM_DIGITS; ++digit) {
    const auto value = generator() & HEX_MASK;
    suffix.push_back(HEX_DIGITS[value]);
  }
  return suffix;
}
}

ScratchDirectory::ScratchDirectory()
{
  auto error = std::error_code{};
  path_ = std::filesystem::temp_directory_path(error) /
          ("nacar-test-" + randomSuffix());
  std::filesystem::create_directories(path_, error);
}

ScratchDirectory::~ScratchDirectory()
{
  auto error = std::error_code{};
  std::filesystem::remove_all(path_, error);
}

const std::filesystem::path& ScratchDirectory::path() const
{
  return path_;
}

RestoredPermissions::RestoredPermissions(std::filesystem::path path)
    : path_{std::move(path)}
{
}

RestoredPermissions::~RestoredPermissions()
{
  auto error = std::error_code{};
  std::filesystem::permissions(path_, std::filesystem::perms::owner_all, error);
}

void writeFile(const std::filesystem::path& file, std::string_view contents)
{
  auto error = std::error_code{};
  std::filesystem::create_directories(file.parent_path(), error);
  auto stream = std::ofstream{file, std::ios::binary | std::ios::trunc};
  stream.write(contents.data(), static_cast<std::streamsize>(contents.size()));
}

std::vector<std::uint8_t> toBytes(std::string_view text)
{
  auto bytes = std::vector<std::uint8_t>{};
  for (const auto value : text) {
    bytes.push_back(static_cast<std::uint8_t>(value));
  }
  return bytes;
}
}
