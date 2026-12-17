#pragma once

#include "base/time/tzif.hxx"

#include <chrono>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <span>
#include <string>
#include <string_view>

namespace nacar::tz_detail
{
struct TzifTimeZoneSpec
{
  std::string name;
  TzifData data;
};

class TzifTimeZone final : public TimeZone
{
  struct Passkey
  {
  };

public:
  TzifTimeZone(Passkey, TzifTimeZoneSpec spec);

  static Result<std::unique_ptr<TzifTimeZone>>
  create(std::string name, std::span<const std::uint8_t> tzif);
  static Result<std::unique_ptr<TzifTimeZone>>
  createFromRule(std::string name, std::string_view rule);

  std::string_view name() const override;
  Result<Instant> toInstant(const ToInstantInput& input) const override;
  Result<Instant> startOfDay(CivilDate date) const override;
  CivilDate dateOf(Instant instant) const override;
  CivilTime timeOf(Instant instant) const override;
  std::chrono::minutes offsetAt(Instant instant) const override;

private:
  std::string name_;
  TzifData data_;
};
}
