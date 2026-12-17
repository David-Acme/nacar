#include "base/time/tz-source.hxx"
#include "tz-bytes.hxx"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <ios>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <string>
#include <string_view>
#include <system_error>

namespace
{
constexpr std::string_view EXPECTED_ZONE = "Asia/Tokyo";
constexpr std::string_view EMPTY_TZ_ZONE = "UTC";
constexpr std::string_view TOKYO_INSTANT = "2026-06-15T00:00:00Z";
constexpr std::string_view UTC_FALLBACK = "UTC fallback\n";
constexpr std::string_view RULE_ZONE = "EST5EDT,M3.2.0,M11.1.0";
constexpr std::string_view WINTER_INSTANT = "2026-01-15T12:00:00Z";
constexpr std::int32_t TOKYO_OFFSET_SECONDS = 32400;

void report(const std::string& line)
{
  static_cast<void>(std::fwrite(line.data(), 1, line.size(), stdout));
  static_cast<void>(std::fwrite(line.data(), 1, line.size(), stderr));
}

bool writeText(const std::filesystem::path& file, const std::string& text)
{
  auto error = std::error_code{};
  std::filesystem::create_directories(file.parent_path(), error);
  auto stream = std::ofstream{file, std::ios::binary};
  stream.write(text.data(), static_cast<std::streamsize>(text.size()));
  return static_cast<bool>(stream);
}

bool writeTokyoFile(const std::filesystem::path& file)
{
  auto spec = nacar::tz_fixture::TzifSpec{};
  spec.types = {
      nacar::tz_fixture::TypeSpec{.utcOffsetSeconds = TOKYO_OFFSET_SECONDS,
                                  .isDst = false,
                                  .designation = 0}};
  spec.designations = std::string{"JST\0", 4};
  const auto bytes = nacar::tz_fixture::encodeTzif(spec);
  return writeText(file, std::string(bytes.begin(), bytes.end()));
}

bool tokyoOffsetAt(const nacar::TimeZone& zone, std::string_view instant)
{
  const auto parsed = nacar::parseInstant(instant);
  return parsed && zone.offsetAt(*parsed) ==
                       std::chrono::minutes{TOKYO_OFFSET_SECONDS / 60};
}

bool isUtcEverywhere(const nacar::TimeZone& zone)
{
  if (zone.name() != "UTC") {
    return false;
  }
  for (const auto* text : {"1883-11-18T12:00:00Z", "2026-06-15T00:00:00Z",
                           "9999-12-31T23:59:59Z"}) {
    const auto instant = nacar::parseInstant(text);
    if (!instant || zone.offsetAt(*instant) != std::chrono::minutes{0}) {
      return false;
    }
  }
  return true;
}
}

int main(int argc, char* const* argv)
{
  if (argc != 2) {
    return 2;
  }
  const auto scenario = std::string_view{argv[1]};
  if (scenario == "control") {
    return 0;
  }
  if (scenario == "tz-environment") {
    const auto zone = nacar::tz_detail::currentZoneName();
    if (!zone || *zone != EXPECTED_ZONE) {
      return 1;
    }
    report(*zone + "\n");
    return 0;
  }
  if (scenario == "tz-invalid") {
    const auto zone = nacar::tz_detail::currentZoneName();
    if (zone ||
        !nacar::is(zone.error(), nacar::time_errors::INVALID_TIME_ZONE_NAME)) {
      return 1;
    }
    report("invalid\n");
    return 0;
  }
  if (scenario == "tz-empty") {
    const auto zone = nacar::tz_detail::currentZoneName();
    if (!zone || *zone != EMPTY_TZ_ZONE) {
      return 1;
    }
    report(*zone + "\n");
    return 0;
  }
  if (scenario == "tz-rule") {
    const auto zone = nacar::findSystemTimeZone();
    const auto winter = nacar::parseInstant(WINTER_INSTANT);
    if (!zone || !winter || (*zone)->name() != RULE_ZONE ||
        &nacar::systemTimeZone() != *zone ||
        (*zone)->offsetAt(*winter) != std::chrono::minutes{-300}) {
      return 1;
    }
    report(std::string{RULE_ZONE} + " -05:00\n");
    return 0;
  }
  if (scenario == "tz-path-system") {
    const auto zone = nacar::findSystemTimeZone();
    if (!zone || (*zone)->name() != EXPECTED_ZONE ||
        !tokyoOffsetAt(**zone, TOKYO_INSTANT)) {
      return 1;
    }
    report(std::string{EXPECTED_ZONE} + " +09:00\n");
    return 0;
  }
  if (scenario == "tz-path-file") {
    const auto* tz = std::getenv("TZ");
    if (tz == nullptr || !writeTokyoFile(tz)) {
      return 1;
    }
    const auto zone = nacar::findSystemTimeZone();
    if (!zone || (*zone)->name() != EXPECTED_ZONE ||
        !tokyoOffsetAt(**zone, TOKYO_INSTANT)) {
      return 1;
    }
    report(std::string{EXPECTED_ZONE} + " +09:00\n");
    return 0;
  }
  if (scenario == "tz-path-invalid") {
    const auto* tz = std::getenv("TZ");
    if (tz == nullptr || !writeText(tz, "not a TZif file\n")) {
      return 1;
    }
    const auto zone = nacar::findSystemTimeZone();
    if (zone || !nacar::is(zone.error(), nacar::time_errors::INVALID_TZIF) ||
        !isUtcEverywhere(nacar::systemTimeZone())) {
      return 1;
    }
    report(std::string{UTC_FALLBACK});
    return 0;
  }
  if (scenario == "tz-path-missing") {
    const auto zone = nacar::findSystemTimeZone();
    if (zone ||
        !nacar::is(zone.error(), nacar::time_errors::TZDATA_UNAVAILABLE) ||
        !isUtcEverywhere(nacar::systemTimeZone())) {
      return 1;
    }
    report(std::string{UTC_FALLBACK});
    return 0;
  }
  if (scenario == "system-zone-set") {
    const auto zone = nacar::findSystemTimeZone();
    const auto instant = nacar::parseInstant(TOKYO_INSTANT);
    if (!zone || !instant || (*zone)->name() != EXPECTED_ZONE ||
        &nacar::systemTimeZone() != *zone ||
        (*zone)->offsetAt(*instant) != std::chrono::minutes{540}) {
      return 1;
    }
    report(std::string{EXPECTED_ZONE} + " +09:00\n");
    return 0;
  }
  if (scenario == "system-zone-unset") {
    const auto zone = nacar::findSystemTimeZone();
    const auto& system = nacar::systemTimeZone();
    if (zone) {
      if (&system != *zone) {
        return 1;
      }
      report(std::string{system.name()} + "\n");
      return 0;
    }
    if (!isUtcEverywhere(system)) {
      return 1;
    }
    report(std::string{UTC_FALLBACK});
    return 0;
  }
  if (scenario == "system-zone-invalid") {
    const auto zone = nacar::findSystemTimeZone();
    if (zone ||
        !nacar::is(zone.error(), nacar::time_errors::UNKNOWN_TIME_ZONE) ||
        !isUtcEverywhere(nacar::systemTimeZone())) {
      return 1;
    }
    report(std::string{UTC_FALLBACK});
    return 0;
  }
  if (scenario == "system-zone-broken-data") {
    const auto tzdir = std::filesystem::path{std::getenv("TZDIR")};
    if (!writeText(tzdir / "Asia/Tokyo", "not a TZif file\n")) {
      return 1;
    }
    const auto zone = nacar::findSystemTimeZone();
    if (zone || !nacar::is(zone.error(), nacar::time_errors::INVALID_TZIF) ||
        !isUtcEverywhere(nacar::systemTimeZone())) {
      return 1;
    }
    report(std::string{UTC_FALLBACK});
    return 0;
  }
  return 2;
}
