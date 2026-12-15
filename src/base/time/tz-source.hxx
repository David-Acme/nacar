#pragma once

#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::tz_detail
{
struct ZoneEnvironment
{
  std::filesystem::path root = "/";
  std::optional<std::string> tz = std::nullopt;
  std::optional<std::string> tzdir = std::nullopt;
};

Result<std::vector<std::uint8_t>> loadZoneData(std::string_view ianaName);
Result<std::string> currentZoneName();
bool isValidZoneName(std::string_view name);
std::span<const std::uint8_t> bundledTzdata();

ZoneEnvironment processEnvironment();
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
}
