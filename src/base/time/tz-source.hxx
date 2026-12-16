#pragma once

#include "base/time/environment.hxx"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::tz_detail
{
inline constexpr std::string_view ZONEINFO_MARKER = "zoneinfo/";
inline constexpr std::size_t MAX_TZIF_FILE_SIZE = std::size_t{1024} * 1024;
inline constexpr std::size_t MAX_SEARCH_ENTRIES = 4096;
inline constexpr ErrorDefinition LOCALTIME_IS_FILE{
    .code = "time.localtime-is-file",
    .message = "The current zone is the regular file /etc/localtime"};

struct ZoneEnvironment
{
  std::filesystem::path root = "/";
  std::optional<std::string> tz = std::nullopt;
  std::optional<std::string> tzdir = std::nullopt;
};

enum class SystemZoneForm : std::uint8_t
{
  byName,
  tzif,
  rule
};

struct SystemZone
{
  SystemZoneForm form = SystemZoneForm::byName;
  std::string name;
  std::vector<std::uint8_t> tzif;
  std::string rule;
};

Result<std::vector<std::uint8_t>> loadZoneData(std::string_view ianaName);
Result<std::vector<std::uint8_t>>
loadZoneData(const ZoneEnvironment& environment, std::string_view ianaName);
Result<std::string> currentZoneName();
bool isValidZoneName(std::string_view name);
std::span<const std::uint8_t> bundledTzdata();

using EnvironmentReader = Result<std::optional<std::string>> (*)(const char*);
Result<ZoneEnvironment>
processEnvironment(EnvironmentReader read = environmentText);
Result<std::string> validatedZoneName(std::string_view name);
Result<std::string> zoneNameFromTz(std::string_view tz);
Result<std::vector<std::uint8_t>>
readZoneFile(const std::filesystem::path& file);
std::optional<std::filesystem::path>
exactZoneFile(const std::filesystem::path& zoneinfo, std::string_view ianaName);
std::optional<std::filesystem::path>
systemZoneFile(const std::filesystem::path& zoneinfo,
               std::string_view ianaName);
Result<std::vector<std::uint8_t>>
zoneDataFromTzdata(std::span<const std::uint8_t> tzdata,
                   std::string_view ianaName);
std::optional<std::string_view> ianaZoneForWindowsKey(std::string_view key);

Result<std::string> currentZoneNameIn(const ZoneEnvironment& environment);
Result<std::vector<std::uint8_t>>
systemZoneData(const ZoneEnvironment& environment, std::string_view ianaName);
Result<SystemZone> currentSystemZone(const ZoneEnvironment& environment);
std::filesystem::path zoneinfoDirectory(const ZoneEnvironment& environment);
}
