#include "base/time/tzif-time-zone.hxx"

#include "base/time/posix-tz.hxx"
#include "base/time/tzif.hxx"
#include "base/time/zone-fields.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::tz_detail
{
namespace
{
constexpr std::size_t MAX_AMBIGUOUS_CANDIDATES = 2;

struct Period
{
  std::int64_t offset = 0;
  std::optional<std::int64_t> end;
};

struct Candidate
{
  std::int64_t instant = 0;
  std::int64_t offset = 0;
};

struct Resolution
{
  std::size_t count = 0;
  Candidate first;
  Candidate second;
  std::int64_t gap = 0;
};

Period footerPeriod(const PosixTzRule& rule, std::int64_t utcSeconds)
{
  return Period{.offset = offsetAt(rule, utcSeconds).utcOffsetSeconds,
                .end = nextTransition(rule, utcSeconds)};
}

Period periodAt(const TzifData& data, std::int64_t utcSeconds)
{
  const auto& times = data.transitionTimes;
  const auto after = static_cast<std::size_t>(
      std::ranges::upper_bound(times, utcSeconds) - times.begin());
  if (after < times.size()) {
    const auto type =
        after == 0 ? std::uint8_t{0} : data.transitionTypes[after - 1];
    return Period{.offset = data.types[type].utcOffsetSeconds,
                  .end = times[after]};
  }
  if (data.footer) {
    return footerPeriod(*data.footer, utcSeconds);
  }
  const auto type =
      times.empty() ? std::uint8_t{0} : data.transitionTypes.back();
  return Period{.offset = data.types[type].utcOffsetSeconds,
                .end = std::nullopt};
}

std::int64_t clampToSupported(std::int64_t utcSeconds)
{
  return std::clamp(utcSeconds, zone_fields::FIRST_SUPPORTED_SECOND,
                    zone_fields::LAST_SUPPORTED_SECOND);
}

std::int64_t offsetSecondsAt(const TzifData& data, std::int64_t utcSeconds)
{
  const auto utc = clampToSupported(utcSeconds);
  const auto& times = data.transitionTimes;
  if (data.footer && std::ranges::upper_bound(times, utc) == times.end()) {
    return offsetAt(*data.footer, utc).utcOffsetSeconds;
  }
  return periodAt(data, utc).offset;
}

void record(Resolution& resolution, const Candidate& candidate)
{
  if (resolution.count == 0) {
    resolution.first = candidate;
  }
  else if (resolution.count == 1) {
    resolution.second = candidate;
  }
  resolution.count = std::min(resolution.count + 1, MAX_AMBIGUOUS_CANDIDATES);
}

Resolution resolveLocal(const TzifData& data, std::int64_t localSeconds)
{
  const auto high = localSeconds + MAX_UTC_OFFSET_SECONDS;
  auto start = localSeconds - MAX_UTC_OFFSET_SECONDS;
  auto period = periodAt(data, start);
  auto resolution = Resolution{};
  auto gapFound = false;
  while (true) {
    const auto candidate = localSeconds - period.offset;
    if (candidate >= start && (!period.end || candidate < *period.end)) {
      record(resolution,
             Candidate{.instant = candidate, .offset = period.offset});
    }
    else if (candidate < start && !gapFound) {
      resolution.gap = start;
      gapFound = true;
    }
    if (!period.end || *period.end > high) {
      return resolution;
    }
    start = *period.end;
    period = periodAt(data, start);
  }
}

Result<std::int64_t> offsetFor(const Resolution& resolution,
                               Ambiguity ambiguity)
{
  if (resolution.count == 0) {
    return fail(time_errors::NONEXISTENT_LOCAL_TIME);
  }
  if (resolution.count == 1) {
    return resolution.first.offset;
  }
  if (ambiguity == Ambiguity::reject) {
    return fail(time_errors::AMBIGUOUS_LOCAL_TIME);
  }
  if (ambiguity == Ambiguity::latest) {
    return resolution.second.offset;
  }
  return resolution.first.offset;
}
}

TzifTimeZone::TzifTimeZone(Passkey, TzifTimeZoneSpec spec)
    : name_{std::move(spec.name)}, data_{std::move(spec.data)}
{
}

Result<std::unique_ptr<TzifTimeZone>>
TzifTimeZone::create(std::string name, std::span<const std::uint8_t> tzif)
{
  auto data = parseTzif(tzif);
  if (!data) {
    return tl::unexpected<Error>{data.error()};
  }
  return std::make_unique<TzifTimeZone>(Passkey{},
                                        TzifTimeZoneSpec{.name =
                                                             std::move(name),
                                                         .data =
                                                             std::move(*data)});
}

Result<std::unique_ptr<TzifTimeZone>>
TzifTimeZone::createFromRule(std::string name, std::string_view rule)
{
  auto parsed = parsePosixTz(rule);
  if (!parsed) {
    return tl::unexpected<Error>{parsed.error()};
  }
  auto data = TzifData{};
  data.types.push_back(
      TzifType{.utcOffsetSeconds = parsed->standardUtcOffsetSeconds,
               .isDst = false});
  data.footer = *parsed;
  return std::make_unique<TzifTimeZone>(Passkey{},
                                        TzifTimeZoneSpec{.name =
                                                             std::move(name),
                                                         .data =
                                                             std::move(data)});
}

std::string_view TzifTimeZone::name() const
{
  return name_;
}

Result<Instant> TzifTimeZone::toInstant(const ToInstantInput& input) const
{
  const auto local = zone_fields::localSecondsOf(input.date, input.time);
  if (!local) {
    return tl::unexpected<Error>{local.error()};
  }
  const auto offset = offsetFor(resolveLocal(data_, *local), input.ambiguity);
  if (!offset) {
    return tl::unexpected<Error>{offset.error()};
  }
  return zone_fields::instantOfSeconds(*local - *offset);
}

Result<Instant> TzifTimeZone::startOfDay(CivilDate date) const
{
  const auto local = zone_fields::localSecondsOf(date, CivilTime{});
  if (!local) {
    return tl::unexpected<Error>{local.error()};
  }
  const auto resolution = resolveLocal(data_, *local);
  if (resolution.count == 0) {
    return zone_fields::instantOfSeconds(resolution.gap);
  }
  return zone_fields::instantOfSeconds(*local - resolution.first.offset);
}

CivilDate TzifTimeZone::dateOf(Instant instant) const
{
  const auto utc = zone_fields::wholeSecondsOf(instant);
  return zone_fields::civilDateOf(utc + offsetSecondsAt(data_, utc));
}

CivilTime TzifTimeZone::timeOf(Instant instant) const
{
  const auto utc = zone_fields::wholeSecondsOf(instant);
  return zone_fields::civilTimeOf(utc + offsetSecondsAt(data_, utc));
}

std::chrono::minutes TzifTimeZone::offsetAt(Instant instant) const
{
  return std::chrono::duration_cast<std::chrono::minutes>(std::chrono::seconds{
      offsetSecondsAt(data_, zone_fields::wholeSecondsOf(instant))});
}
}
