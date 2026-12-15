#include "base/time/tz-source.hxx"

#include "base/time/environment.hxx"
#include "base/time/packed-tzdata.hxx"
#include "base/time/tzdata/windows-zones.hxx"
#include "tzdata-config.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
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
constexpr std::string_view UTC_ZONE_NAME = "UTC";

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

ZoneEnvironment processEnvironment()
{
  return ZoneEnvironment{.tz = environmentValue("TZ"),
                         .tzdir = environmentValue("TZDIR")};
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
  return validatedZoneName(tz);
}

Result<std::vector<std::uint8_t>>
readZoneFile(const std::filesystem::path& file)
{
  auto stream = std::ifstream{file, std::ios::binary};
  if (!stream) {
    return fail(time_errors::TZDATA_UNAVAILABLE, file.string());
  }
  const auto contents = std::string{std::istreambuf_iterator<char>{stream},
                                    std::istreambuf_iterator<char>{}};
  return std::vector<std::uint8_t>(contents.begin(), contents.end());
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
  if (!isValidZoneName(ianaName)) {
    return fail(time_errors::INVALID_TIME_ZONE_NAME, std::string{ianaName});
  }
  if constexpr (TZDATA_BUNDLED) {
    return zoneDataFromTzdata(bundledTzdata(), ianaName);
  }
  else {
    return systemZoneData(processEnvironment(), ianaName);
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
}
