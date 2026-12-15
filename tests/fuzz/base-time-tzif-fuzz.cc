#include "base/time/tzif-time-zone.hxx"
#include "base/time/tzif.hxx"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <span>

namespace
{
constexpr std::size_t SAMPLES = 8;
constexpr std::size_t SAMPLE_BYTES = 8;
constexpr std::uint64_t BYTE_BITS = 8;
constexpr std::int64_t SAMPLE_RANGE = 400000000000;
constexpr std::int64_t SAMPLE_START = -200000000000;

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

std::int64_t sampleSeconds(std::span<const std::uint8_t> bytes,
                           std::size_t sample)
{
  auto value = std::uint64_t{0};
  const auto start = sample * SAMPLE_BYTES;
  for (auto index = std::size_t{0}; index < SAMPLE_BYTES; ++index) {
    const auto position = start + index;
    const auto byte =
        position < bytes.size() ? bytes[position] : std::uint8_t{0};
    value = (value << BYTE_BITS) | std::uint64_t{byte};
  }
  return SAMPLE_START + static_cast<std::int64_t>(
                            value % static_cast<std::uint64_t>(SAMPLE_RANGE));
}

nacar::CivilDate dateOfSeconds(std::int64_t seconds)
{
  constexpr std::int64_t SECONDS_PER_DAY = 86400;
  auto days = seconds / SECONDS_PER_DAY;
  if (seconds % SECONDS_PER_DAY < 0) {
    --days;
  }
  return nacar::CivilDate{
      std::chrono::sys_days{std::chrono::days{static_cast<int>(days)}}};
}

nacar::CivilTime timeOfSeconds(std::int64_t seconds)
{
  constexpr std::int64_t SECONDS_PER_DAY = 86400;
  constexpr std::int64_t SECONDS_PER_MINUTE = 60;
  auto secondOfDay = seconds % SECONDS_PER_DAY;
  if (secondOfDay < 0) {
    secondOfDay += SECONDS_PER_DAY;
  }
  return nacar::CivilTime{
      std::chrono::minutes{secondOfDay / SECONDS_PER_MINUTE}};
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::span<const std::uint8_t>{data, size};
  const auto parsed = nacar::tz_detail::parseTzif(bytes);
  auto zone = nacar::tz_detail::TzifTimeZone::create("fuzz", bytes);
  require(parsed.has_value() == zone.has_value());
  if (!zone) {
    return 0;
  }
  const auto& tz = **zone;
  require(tz.name() == "fuzz");
  for (auto sample = std::size_t{0}; sample < SAMPLES; ++sample) {
    const auto seconds = sampleSeconds(bytes, sample);
    const auto instant = nacar::instantFromEpochMs(seconds * 1000);
    static_cast<void>(tz.offsetAt(instant));
    static_cast<void>(tz.dateOf(instant));
    static_cast<void>(tz.timeOf(instant));
    const auto date = dateOfSeconds(seconds);
    const auto time = timeOfSeconds(seconds);
    for (const auto ambiguity :
         {nacar::Ambiguity::earliest, nacar::Ambiguity::latest,
          nacar::Ambiguity::reject}) {
      static_cast<void>(
          tz.toInstant(nacar::ToInstantInput{.date = date,
                                             .time = time,
                                             .ambiguity = ambiguity}));
    }
    static_cast<void>(tz.startOfDay(date));
  }
  return 0;
}
