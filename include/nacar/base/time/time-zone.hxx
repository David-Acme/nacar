#pragma once

#include <chrono>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <string_view>

namespace nacar
{
enum class Ambiguity : std::uint8_t
{
  earliest,
  latest,
  reject
};

struct ToInstantInput
{
  CivilDate date{};
  CivilTime time;
  Ambiguity ambiguity = Ambiguity::earliest;
};

class TimeZone
{
public:
  virtual ~TimeZone() = default;

  virtual std::string_view name() const = 0;
  virtual Result<Instant> toInstant(const ToInstantInput& input) const = 0;
  virtual Result<Instant> startOfDay(CivilDate date) const = 0;
  virtual CivilDate dateOf(Instant instant) const = 0;
  virtual CivilTime timeOf(Instant instant) const = 0;
  virtual std::chrono::minutes offsetAt(Instant instant) const = 0;
};

const TimeZone& systemTimeZone();
Result<const TimeZone*> findSystemTimeZone();
Result<const TimeZone*> findTimeZone(std::string_view ianaName);
}
