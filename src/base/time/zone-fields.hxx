#pragma once

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>

namespace nacar::zone_fields
{
inline constexpr std::int64_t FIRST_SUPPORTED_SECOND = -62167219200;
inline constexpr std::int64_t LAST_SUPPORTED_SECOND = 253402300799;

std::int64_t wholeSecondsOf(Instant instant);
Result<std::int64_t> localSecondsOf(CivilDate date, CivilTime time);
Result<Instant> instantOfSeconds(std::int64_t seconds);
CivilDate civilDateOf(std::int64_t localSeconds);
CivilTime civilTimeOf(std::int64_t localSeconds);
}
