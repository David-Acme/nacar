#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

namespace nacar::test
{
class SeededRandom final
{
public:
  explicit SeededRandom(std::uint64_t seed) noexcept : state_{seed} {}

  std::uint64_t next() noexcept
  {
    state_ += GOLDEN_GAMMA;
    auto mixed = state_;
    mixed = (mixed ^ (mixed >> 30U)) * FIRST_MULTIPLIER;
    mixed = (mixed ^ (mixed >> 27U)) * SECOND_MULTIPLIER;
    return mixed ^ (mixed >> 31U);
  }

  std::int64_t between(std::int64_t low, std::int64_t high) noexcept
  {
    const auto width =
        static_cast<std::uint64_t>(high) - static_cast<std::uint64_t>(low);
    const auto offset = width == std::numeric_limits<std::uint64_t>::max()
                            ? next()
                            : next() % (width + 1U);
    return static_cast<std::int64_t>(static_cast<std::uint64_t>(low) + offset);
  }

  std::size_t below(std::size_t bound) noexcept
  {
    return static_cast<std::size_t>(next() % static_cast<std::uint64_t>(bound));
  }

private:
  static constexpr std::uint64_t GOLDEN_GAMMA = 0x9E3779B97F4A7C15U;
  static constexpr std::uint64_t FIRST_MULTIPLIER = 0xBF58476D1CE4E5B9U;
  static constexpr std::uint64_t SECOND_MULTIPLIER = 0x94D049BB133111EBU;

  std::uint64_t state_;
};
}
