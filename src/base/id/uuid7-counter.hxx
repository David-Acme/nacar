#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <nacar/base/id/uuid7.hxx>
#include <nacar/base/time/clock.hxx>
#include <optional>
#include <span>

namespace nacar::id_detail
{
using RandomFill = std::function<void(std::span<std::uint8_t>)>;

class Uuid7Counter
{
public:
  struct Dependencies
  {
    const Clock& clock;
    const RandomFill& random;
  };

  Uuid7::Bytes next(const Dependencies& dependencies);

private:
  std::mutex mutex_;
  std::optional<std::uint64_t> lastMs_;
  std::uint16_t counter_ = 0;
};
}
