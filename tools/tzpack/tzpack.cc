#include "tzpack/tzpack.hxx"

#include "base/time/tz-source.hxx"
#include "tzpack/pack-errors.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::tzpack
{
namespace
{
using Bytes = std::vector<std::uint8_t>;
using Zones = std::map<std::string, Bytes>;

constexpr std::size_t HEADER_SIZE = 24;
constexpr std::size_t VERSION_FIELD_SIZE = 12;

constexpr std::size_t NAME_FIELD_SIZE = 40;
constexpr std::size_t MAX_VERSION_LENGTH = 5;
constexpr std::size_t MAX_TOTAL_SIZE = 0xFFFFFFFFU;
constexpr std::string_view VERSION_PREFIX = "tzdata";
constexpr std::string_view TZIF_MAGIC = "TZif";
constexpr auto BIG_ENDIAN_SHIFTS = std::array<std::uint32_t, 4>{24, 16, 8, 0};

bool isValidVersion(std::string_view version)
{
  return !version.empty() && version.size() <= MAX_VERSION_LENGTH &&
         std::ranges::all_of(version, [](char value) {
           return (value >= '0' && value <= '9') ||
                  (value >= 'a' && value <= 'z');
         });
}

bool hasTzifMagic(const Bytes& bytes)
{
  return bytes.size() >= TZIF_MAGIC.size() &&
         std::ranges::equal(std::span{bytes}.first(TZIF_MAGIC.size()),
                            TZIF_MAGIC, [](std::uint8_t value, char expected) {
                              return static_cast<char>(value) == expected;
                            });
}

struct TextFieldSpec
{
  std::string_view text;
  std::size_t size;
};

void appendText(Bytes& out, TextFieldSpec field)
{
  for (const auto value : field.text) {
    out.push_back(static_cast<std::uint8_t>(value));
  }
  out.resize(out.size() + field.size - field.text.size(), 0);
}

void appendU32(Bytes& out, std::uint32_t value)
{
  for (const auto shift : BIG_ENDIAN_SHIFTS) {
    out.push_back(static_cast<std::uint8_t>(value >> shift));
  }
}

bool isZoneEntry(const std::filesystem::directory_entry& entry)
{
  auto error = std::error_code{};
  return entry.is_symlink(error) || entry.is_regular_file(error);
}

bool isInsideTree(const std::filesystem::path& file,
                  const std::filesystem::path& tree)
{
  const auto relative = file.lexically_relative(tree);
  return !relative.empty() && relative.begin()->string() != "..";
}

Result<Zones> collectZones(const std::filesystem::path& root)
{
  auto zones = Zones{};
  auto error = std::error_code{};
  auto entry = std::filesystem::recursive_directory_iterator{root, error};
  if (error) {
    return fail(pack_errors::UNREADABLE_TREE, root.string());
  }
  const auto tree = std::filesystem::canonical(root, error);
  if (error) {
    return fail(pack_errors::UNREADABLE_TREE, root.string());
  }
  const auto end = std::filesystem::recursive_directory_iterator{};
  while (entry != end) {
    if (isZoneEntry(*entry)) {
      const auto name = entry->path().lexically_relative(root).generic_string();
      if (!tz_detail::isValidZoneName(name)) {
        return fail(pack_errors::INVALID_ZONE_NAME, name);
      }
      auto resolveError = std::error_code{};
      const auto file = std::filesystem::canonical(entry->path(), resolveError);
      if (resolveError) {
        return fail(pack_errors::UNREADABLE_FILE, name);
      }
      if (!isInsideTree(file, tree)) {
        return fail(pack_errors::LINK_OUTSIDE_TREE, name);
      }
      auto kindError = std::error_code{};
      if (!std::filesystem::is_regular_file(file, kindError)) {
        return fail(pack_errors::UNREADABLE_FILE, name);
      }
      auto bytes = tz_detail::readZoneFile(file);
      if (!bytes) {
        return fail(pack_errors::UNREADABLE_FILE, name);
      }
      if (!hasTzifMagic(*bytes)) {
        return fail(pack_errors::INVALID_ZONE_FILE, name);
      }
      zones.emplace(name, std::move(*bytes));
    }
    entry.increment(error);
    if (error) {
      return fail(pack_errors::UNREADABLE_TREE, root.string());
    }
  }
  return zones;
}
}

Result<std::uint32_t> checkedPackedSize(std::uint64_t size)
{
  if (size > MAX_TOTAL_SIZE) {
    return fail(pack_errors::TOO_LARGE, std::to_string(size));
  }
  return static_cast<std::uint32_t>(size);
}

Result<Bytes> packZoneTree(const std::filesystem::path& root,
                           std::string_view version)
{
  if (!isValidVersion(version)) {
    return fail(pack_errors::INVALID_VERSION, std::string{version});
  }
  auto zones = collectZones(root);
  if (!zones) {
    return tl::unexpected{zones.error()};
  }
  if (zones->empty()) {
    return fail(pack_errors::EMPTY_TREE, root.string());
  }
  auto data = Bytes{};
  auto starts = std::map<Bytes, std::size_t>{};
  auto index = Bytes{};
  for (const auto& [name, blob] : *zones) {
    const auto placement = starts.try_emplace(blob, data.size());
    if (placement.second) {
      data.insert(data.end(), blob.begin(), blob.end());
    }
    appendText(index, TextFieldSpec{.text = name, .size = NAME_FIELD_SIZE});
    appendU32(index, static_cast<std::uint32_t>(placement.first->second));
    appendU32(index, static_cast<std::uint32_t>(blob.size()));
    appendU32(index, 0);
  }
  const auto indexOffset = HEADER_SIZE;
  const auto dataOffset = indexOffset + index.size();
  const auto totalSize = checkedPackedSize(dataOffset + data.size());
  if (!totalSize) {
    return tl::unexpected{totalSize.error()};
  }
  auto out = Bytes{};
  out.reserve(*totalSize);
  const auto versionName = std::string{VERSION_PREFIX} + std::string{version};
  appendText(out,
             TextFieldSpec{.text = versionName, .size = VERSION_FIELD_SIZE});
  appendU32(out, static_cast<std::uint32_t>(indexOffset));
  appendU32(out, static_cast<std::uint32_t>(dataOffset));
  appendU32(out, *totalSize);
  out.insert(out.end(), index.begin(), index.end());
  out.insert(out.end(), data.begin(), data.end());
  return out;
}
}
