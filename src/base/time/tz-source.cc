#include "base/time/tz-source.hxx"

#include "base/time/packed-tzdata.hxx"
#include "base/time/posix-tz.hxx"
#include "base/time/tzdata/windows-zones.hxx"
#include "tzdata-config.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::tz_detail
{
namespace
{
constexpr std::size_t MAX_ZONE_NAME_SIZE = 39;
constexpr std::size_t MAX_COMPONENT_SIZE = 14;
constexpr std::size_t MAX_LINK_HOPS = 8;
constexpr std::size_t READ_CHUNK_SIZE = 8192;
constexpr std::string_view UTC_ZONE_NAME = "UTC";
constexpr std::string_view LOCALTIME_ZONE_NAME = "/etc/localtime";
constexpr auto SKIPPED_SEARCH_NAMES =
    std::array<std::string_view, 5>{"posix", "right", "localtime", "posixrules",
                                    "Factory"};

bool isAllowedCharacter(char value)
{
  return (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
         (value >= '0' && value <= '9') || value == '.' || value == '-' ||
         value == '_' || value == '+';
}

bool isValidComponent(std::string_view component)
{
  return !component.empty() && component.size() <= MAX_COMPONENT_SIZE &&
         component.front() != '-' && component != "." && component != ".." &&
         std::ranges::all_of(component, isAllowedCharacter);
}

std::string pathZoneName(std::string_view path)
{
  const auto marker = path.rfind(ZONEINFO_MARKER);
  if (marker != std::string_view::npos) {
    const auto part = path.substr(marker + ZONEINFO_MARKER.size());
    if (isValidZoneName(part)) {
      return std::string{part};
    }
  }
  return std::string{path};
}

Result<std::vector<std::uint8_t>>
readTzifFile(const std::filesystem::path& file, std::string_view detail)
{
  auto error = std::error_code{};
  if (!std::filesystem::is_regular_file(file, error)) {
    return fail(time_errors::TZDATA_UNAVAILABLE, std::string{detail});
  }
  auto contents = readZoneFile(file);
  if (!contents) {
    return fail(*contents.error().definition, std::string{detail});
  }
  return contents;
}

SystemZone namedZone(std::string name)
{
  return SystemZone{.form = SystemZoneForm::byName,
                    .name = std::move(name),
                    .tzif = {},
                    .rule = {}};
}

SystemZone tzifZone(std::string name, std::vector<std::uint8_t> bytes)
{
  return SystemZone{.form = SystemZoneForm::tzif,
                    .name = std::move(name),
                    .tzif = std::move(bytes),
                    .rule = {}};
}

SystemZone ruleZone(std::string_view tz)
{
  return SystemZone{.form = SystemZoneForm::rule,
                    .name = std::string{tz},
                    .tzif = {},
                    .rule = std::string{tz}};
}

Result<SystemZone> tzifFileZone(const ZoneEnvironment& environment,
                                std::string_view path)
{
  auto bytes =
      readTzifFile(environment.root / std::filesystem::path{path.substr(1)},
                   path);
  if (!bytes) {
    return tl::unexpected{bytes.error()};
  }
  return tzifZone(pathZoneName(path), std::move(*bytes));
}

Result<SystemZone> zoneFromTz(const ZoneEnvironment& environment,
                              std::string_view tz)
{
  if (tz.empty()) {
    return namedZone(std::string{UTC_ZONE_NAME});
  }
  if (tz.front() == ':') {
    tz.remove_prefix(1);
  }
  if (tz.starts_with('/')) {
    return tzifFileZone(environment, tz);
  }
  if (isValidZoneName(tz)) {
    auto data = loadZoneData(environment, tz);
    if (data) {
      return namedZone(std::string{tz});
    }
    if (parsePosixTz(tz).has_value()) {
      return ruleZone(tz);
    }
    return tl::unexpected{data.error()};
  }
  if (parsePosixTz(tz).has_value()) {
    return ruleZone(tz);
  }
  return fail(time_errors::INVALID_TIME_ZONE_NAME, std::string{tz});
}

std::optional<std::string> linkTarget(const std::filesystem::path& zoneinfo,
                                      std::string_view alias)
{
  auto stream = std::ifstream{zoneinfo / "tzdata.zi"};
  for (auto line = std::string{}; std::getline(stream, line);) {
    const auto text = std::string_view{line};
    if (!text.starts_with("L ")) {
      continue;
    }
    const auto pair = text.substr(2);
    const auto space = pair.find(' ');
    if (space != std::string_view::npos && pair.substr(space + 1) == alias) {
      return std::string{pair.substr(0, space)};
    }
  }
  return std::nullopt;
}

std::string canonicalZoneName(const std::filesystem::path& zoneinfo,
                              std::string name)
{
  for (std::size_t hops = 0; hops < MAX_LINK_HOPS; ++hops) {
    auto target = linkTarget(zoneinfo, name);
    if (!target || !isValidZoneName(*target)) {
      break;
    }
    name = std::move(*target);
  }
  return name;
}

std::optional<std::vector<std::filesystem::path>>
sortedEntries(const std::filesystem::path& directory, std::size_t limit)
{
  auto entries = std::vector<std::filesystem::path>{};
  auto error = std::error_code{};
  auto iterator = std::filesystem::directory_iterator{directory, error};
  const auto end = std::filesystem::directory_iterator{};
  while (!error && iterator != end) {
    if (entries.size() == limit) {
      return std::nullopt;
    }
    entries.push_back(iterator->path());
    iterator.increment(error);
  }
  std::ranges::sort(entries);
  return entries;
}

struct ZoneSearchRequest
{
  const std::filesystem::path& zoneinfo;
  const std::filesystem::path& directory;
  std::span<const std::uint8_t> bytes;
};

std::optional<std::string> searchZoneinfo(ZoneSearchRequest request)
{
  const auto& zoneinfo = request.zoneinfo;
  const auto& directory = request.directory;
  const auto& bytes = request.bytes;
  auto error = std::error_code{};
  auto listed = std::size_t{0};
  auto pending = std::vector<std::filesystem::path>{};
  const auto list = [&](const std::filesystem::path& from) {
    auto entries = sortedEntries(from, MAX_SEARCH_ENTRIES - listed);
    if (!entries) {
      return false;
    }
    listed += entries->size();
    std::ranges::reverse(*entries);
    pending.insert(pending.end(), entries->begin(), entries->end());
    return true;
  };
  if (!list(directory)) {
    return std::nullopt;
  }
  while (!pending.empty()) {
    const auto entry = pending.back();
    pending.pop_back();
    const auto text = entry.filename().string();
    if (std::ranges::find(SKIPPED_SEARCH_NAMES, text) !=
        SKIPPED_SEARCH_NAMES.end()) {
      continue;
    }
    if (std::filesystem::is_directory(
            std::filesystem::symlink_status(entry, error))) {
      if (!list(entry)) {
        return std::nullopt;
      }
      continue;
    }
    if (!std::filesystem::is_regular_file(entry, error) ||
        std::filesystem::file_size(entry, error) != bytes.size()) {
      continue;
    }
    const auto contents = readZoneFile(entry);
    if (!contents || !std::ranges::equal(*contents, bytes)) {
      continue;
    }
    auto name = entry.lexically_relative(zoneinfo).generic_string();
    if (isValidZoneName(name)) {
      return name;
    }
  }
  return std::nullopt;
}

Result<SystemZone> etcLocalFileZone(const ZoneEnvironment& environment)
{
  auto bytes =
      readTzifFile(environment.root / "etc/localtime", "/etc/localtime");
  if (!bytes) {
    return tl::unexpected{bytes.error()};
  }
  const auto zoneinfo = zoneinfoDirectory(environment);
  const auto name = searchZoneinfo(ZoneSearchRequest{.zoneinfo = zoneinfo,
                                                     .directory = zoneinfo,
                                                     .bytes = *bytes});
  if (!name) {
    return tzifZone(std::string{LOCALTIME_ZONE_NAME}, std::move(*bytes));
  }
  return tzifZone(canonicalZoneName(zoneinfo, *name), std::move(*bytes));
}
}

bool isValidZoneName(std::string_view name)
{
  if (name.size() > MAX_ZONE_NAME_SIZE) {
    return false;
  }
  auto remaining = name;
  while (true) {
    const auto slash = remaining.find('/');
    if (!isValidComponent(remaining.substr(0, slash))) {
      return false;
    }
    if (slash == std::string_view::npos) {
      return true;
    }
    remaining.remove_prefix(slash + 1);
  }
}

Result<ZoneEnvironment> processEnvironment(EnvironmentReader read)
{
  auto tz = read("TZ");
  if (!tz) {
    return tl::unexpected{tz.error()};
  }
  return ZoneEnvironment{.tz = std::move(*tz),
                         .tzdir = read("TZDIR").value_or(std::nullopt)};
}

Result<std::string> validatedZoneName(std::string_view name)
{
  if (!isValidZoneName(name)) {
    return fail(time_errors::INVALID_TIME_ZONE_NAME, std::string{name});
  }
  return std::string{name};
}

Result<std::string> zoneNameFromTz(std::string_view tz)
{
  if (tz.empty()) {
    return std::string{UTC_ZONE_NAME};
  }
  if (tz.front() == ':') {
    tz.remove_prefix(1);
  }
  if (tz.starts_with('/')) {
    return pathZoneName(tz);
  }
  if (isValidZoneName(tz) || parsePosixTz(tz).has_value()) {
    return std::string{tz};
  }
  return fail(time_errors::INVALID_TIME_ZONE_NAME, std::string{tz});
}

Result<std::vector<std::uint8_t>>
readZoneFile(const std::filesystem::path& file)
{
  auto stream = std::ifstream{file, std::ios::binary};
  if (!stream) {
    return fail(time_errors::TZDATA_UNAVAILABLE, file.string());
  }
  auto contents = std::vector<std::uint8_t>{};
  auto chunk = std::array<char, READ_CHUNK_SIZE>{};
  while (contents.size() <= MAX_TZIF_FILE_SIZE) {
    stream.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
    const auto count = static_cast<std::size_t>(stream.gcount());
    for (const auto byte : std::span{chunk}.first(count)) {
      contents.push_back(static_cast<std::uint8_t>(byte));
    }
    if (stream.eof()) {
      break;
    }
    if (stream.fail()) {
      return fail(time_errors::TZDATA_UNAVAILABLE, file.string());
    }
  }
  if (contents.size() > MAX_TZIF_FILE_SIZE) {
    return fail(time_errors::INVALID_TZIF, file.string());
  }
  return contents;
}

namespace
{
bool hasEntryNamed(const std::filesystem::path& directory,
                   std::string_view name)
{
  auto error = std::error_code{};
  auto entries = std::filesystem::directory_iterator{directory, error};
  const auto end = std::filesystem::directory_iterator{};
  while (!error && entries != end) {
    if (entries->path().filename().string() == name) {
      return true;
    }
    entries.increment(error);
  }
  return false;
}
}

std::optional<std::filesystem::path>
exactZoneFile(const std::filesystem::path& zoneinfo, std::string_view ianaName)
{
  auto directory = zoneinfo;
  auto remaining = ianaName;
  while (true) {
    const auto slash = remaining.find('/');
    const auto component = remaining.substr(0, slash);
    if (!hasEntryNamed(directory, component)) {
      return std::nullopt;
    }
    directory /= component;
    if (slash == std::string_view::npos) {
      break;
    }
    remaining.remove_prefix(slash + 1);
  }
  auto error = std::error_code{};
  if (!std::filesystem::is_regular_file(directory, error)) {
    return std::nullopt;
  }
  return directory;
}

std::optional<std::filesystem::path>
systemZoneFile(const std::filesystem::path& zoneinfo, std::string_view ianaName)
{
  auto name = std::string{ianaName};
  for (std::size_t hops = 0;; ++hops) {
    if (auto file = exactZoneFile(zoneinfo, name)) {
      return file;
    }
    if (hops == MAX_LINK_HOPS) {
      return std::nullopt;
    }
    auto target = linkTarget(zoneinfo, name);
    if (!target || !isValidZoneName(*target)) {
      return std::nullopt;
    }
    name = std::move(*target);
  }
}

std::optional<std::string_view> ianaZoneForWindowsKey(std::string_view key)
{
  const auto found =
      std::ranges::find(WINDOWS_ZONES, key, &WindowsZone::windowsName);
  if (found == WINDOWS_ZONES.end()) {
    return std::nullopt;
  }
  return found->ianaName;
}

Result<std::vector<std::uint8_t>> loadZoneData(std::string_view ianaName)
{
  auto environment = processEnvironment();
  if (!environment) {
    return tl::unexpected{environment.error()};
  }
  return loadZoneData(*environment, ianaName);
}

Result<std::vector<std::uint8_t>>
loadZoneData(const ZoneEnvironment& environment, std::string_view ianaName)
{
  if (!isValidZoneName(ianaName)) {
    return fail(time_errors::INVALID_TIME_ZONE_NAME, std::string{ianaName});
  }
  if constexpr (TZDATA_BUNDLED) {
    return zoneDataFromTzdata(bundledTzdata(), ianaName);
  }
  else {
    return systemZoneData(environment, ianaName);
  }
}

Result<std::vector<std::uint8_t>>
zoneDataFromTzdata(std::span<const std::uint8_t> tzdata,
                   std::string_view ianaName)
{
  const auto packed = parsePackedTzdata(tzdata);
  if (!packed) {
    return tl::unexpected{packed.error()};
  }
  const auto zone = findZone(*packed, ianaName);
  if (!zone) {
    return fail(time_errors::UNKNOWN_TIME_ZONE, std::string{ianaName});
  }
  return std::vector<std::uint8_t>(zone->begin(), zone->end());
}

std::filesystem::path zoneinfoDirectory(const ZoneEnvironment& environment)
{
  if (environment.tzdir) {
    return std::filesystem::path{*environment.tzdir};
  }
  return environment.root / "usr/share/zoneinfo";
}

Result<SystemZone> currentSystemZone(const ZoneEnvironment& environment)
{
  if (environment.tz) {
    return zoneFromTz(environment, *environment.tz);
  }
  auto name = currentZoneNameIn(environment);
  if (name) {
    return namedZone(std::move(*name));
  }
  if (is(name.error(), LOCALTIME_IS_FILE)) {
    return etcLocalFileZone(environment);
  }
  return tl::unexpected{name.error()};
}
}
