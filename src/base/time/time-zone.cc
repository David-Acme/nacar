#include "base/time/tz-source.hxx"
#include "base/time/tzif-time-zone.hxx"

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <nacar/test/fixed-zone.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>

namespace nacar
{
namespace
{
struct ZoneCache
{
  std::mutex mutex;
  std::map<std::string, std::unique_ptr<tz_detail::TzifTimeZone>, std::less<>>
      namedZones;
  std::unique_ptr<tz_detail::TzifTimeZone> systemOwned;
  const TimeZone* systemZone = nullptr;
};

ZoneCache& zoneCache()
{
  static ZoneCache cache;
  return cache;
}

const TimeZone& utcZone()
{
  static const test::FixedZone zone{std::chrono::minutes{0}};
  return zone;
}

Result<const TimeZone*> loadZone(ZoneCache& cache, std::string_view name)
{
  if (const auto cached = cache.namedZones.find(name);
      cached != cache.namedZones.end()) {
    return cached->second.get();
  }
  auto bytes = tz_detail::loadZoneData(name);
  if (!bytes) {
    if (is(bytes.error(), time_errors::INVALID_TIME_ZONE_NAME)) {
      return fail(time_errors::UNKNOWN_TIME_ZONE, std::string{name});
    }
    return tl::unexpected<Error>{bytes.error()};
  }
  auto zone = tz_detail::TzifTimeZone::create(std::string{name}, *bytes);
  if (!zone) {
    return tl::unexpected<Error>{zone.error()};
  }
  const auto inserted =
      cache.namedZones.emplace(std::string{name}, std::move(*zone));
  return inserted.first->second.get();
}
}

const TimeZone& systemTimeZone()
{
  const auto zone = findSystemTimeZone();
  if (zone) {
    return **zone;
  }
  return utcZone();
}

Result<const TimeZone*> findSystemTimeZone()
{
  auto& cache = zoneCache();
  const auto lock = std::scoped_lock{cache.mutex};
  if (cache.systemZone != nullptr) {
    return cache.systemZone;
  }
  auto environment = tz_detail::processEnvironment();
  if (!environment) {
    return tl::unexpected<Error>{environment.error()};
  }
  auto current = tz_detail::currentSystemZone(*environment);
  if (!current) {
    return tl::unexpected<Error>{current.error()};
  }
  if (current->form == tz_detail::SystemZoneForm::byName) {
    auto zone = loadZone(cache, current->name);
    if (!zone) {
      return tl::unexpected<Error>{zone.error()};
    }
    cache.systemZone = *zone;
    return *zone;
  }
  auto owned =
      current->form == tz_detail::SystemZoneForm::tzif
          ? tz_detail::TzifTimeZone::create(current->name, current->tzif)
          : tz_detail::TzifTimeZone::createFromRule(current->name,
                                                    current->rule);
  if (!owned) {
    return tl::unexpected<Error>{owned.error()};
  }
  cache.systemOwned = std::move(*owned);
  cache.systemZone = cache.systemOwned.get();
  return cache.systemZone;
}

Result<const TimeZone*> findTimeZone(std::string_view ianaName)
{
  auto& cache = zoneCache();
  const auto lock = std::scoped_lock{cache.mutex};
  return loadZone(cache, ianaName);
}
}
