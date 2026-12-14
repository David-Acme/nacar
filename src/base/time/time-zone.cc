#include "base/time/chrono-time-zone.hxx"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar
{
namespace
{
constexpr std::size_t MAX_LINK_HOPS = 8;

struct ZoneCache
{
  std::mutex mutex;
  std::map<std::string, std::unique_ptr<ChronoTimeZone>, std::less<>>
      namedZones;
  std::unique_ptr<ChronoTimeZone> systemZone;
};

ZoneCache& zoneCache()
{
  static ZoneCache cache;
  return cache;
}

template <typename Entry>
const Entry* findEntry(const std::vector<Entry>& entries, std::string_view name)
{
  const auto position =
      std::ranges::lower_bound(entries, name, {}, &Entry::name);
  if (position == entries.end() || position->name() != name) {
    return nullptr;
  }
  return &*position;
}

const std::chrono::time_zone* resolveZone(std::string_view name)
{
  const auto& database = std::chrono::get_tzdb();
  auto current = name;
  for (auto hop = std::size_t{0}; hop < MAX_LINK_HOPS; ++hop) {
    if (const auto* zone = findEntry(database.zones, current)) {
      return zone;
    }
    const auto* link = findEntry(database.links, current);
    if (link == nullptr) {
      return nullptr;
    }
    current = link->target();
  }
  return nullptr;
}
}

const TimeZone& systemTimeZone()
{
  auto& cache = zoneCache();
  const auto lock = std::scoped_lock{cache.mutex};
  if (cache.systemZone == nullptr) {
    const auto& zone = *std::chrono::current_zone();
    cache.systemZone =
        std::make_unique<ChronoTimeZone>(std::string{zone.name()}, zone);
  }
  return *cache.systemZone;
}

Result<const TimeZone*> findTimeZone(std::string_view ianaName)
{
  auto& cache = zoneCache();
  const auto lock = std::scoped_lock{cache.mutex};
  if (const auto cached = cache.namedZones.find(ianaName);
      cached != cache.namedZones.end()) {
    return cached->second.get();
  }
  const auto* zone = resolveZone(ianaName);
  if (zone == nullptr) {
    return fail(time_errors::UNKNOWN_TIME_ZONE);
  }
  const auto inserted =
      cache.namedZones
          .emplace(std::string{ianaName},
                   std::make_unique<ChronoTimeZone>(std::string{ianaName},
                                                    *zone));
  return inserted.first->second.get();
}
}
