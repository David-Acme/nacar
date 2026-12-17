#include "base/id/secure-random.hxx"
#include "base/id/uuid7-counter.hxx"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <nacar/base/time/instant.hxx>
#include <nacar/test/manual-clock.hxx>
#include <span>
#include <string_view>
#include <vector>

namespace
{
using nacar::id_detail::RandomFill;
using nacar::id_detail::Uuid7Counter;

constexpr std::int64_t MAX_TIMESTAMP_MS = 281474976710655;

struct FixedRandomSpec
{
  std::uint8_t high;
  std::uint8_t low;
  std::uint8_t tail;
};

RandomFill fixedRandom(FixedRandomSpec spec)
{
  return [high = spec.high, low = spec.low,
          tail = spec.tail](std::span<std::uint8_t> bytes) {
    std::ranges::fill(bytes, tail);
    if (bytes.size() >= 2) {
      bytes[0] = high;
      bytes[1] = low;
    }
  };
}

void readFails()
{
  auto buffer = std::vector<std::uint8_t>(8, 0);
  nacar::id_detail::fillRandom(buffer, [](std::span<std::uint8_t>) {
    return nacar::id_detail::RandomRead{.count = -1, .error = EIO};
  });
}

void readMakesNoProgress()
{
  auto buffer = std::vector<std::uint8_t>(8, 0);
  nacar::id_detail::fillRandom(buffer, [](std::span<std::uint8_t>) {
    return nacar::id_detail::RandomRead{.count = 0, .error = 0};
  });
}

void readOvercounts()
{
  auto buffer = std::vector<std::uint8_t>(8, 0);
  nacar::id_detail::fillRandom(buffer, [](std::span<std::uint8_t>) {
    return nacar::id_detail::RandomRead{.count = 9, .error = 0};
  });
}

void readOvercountsLater()
{
  auto buffer = std::vector<std::uint8_t>(8, 0);
  auto calls = std::size_t{0};
  nacar::id_detail::fillRandom(buffer, [&calls](std::span<std::uint8_t>) {
    ++calls;
    return nacar::id_detail::RandomRead{.count = calls == 1 ? 5 : 4,
                                        .error = 0};
  });
}

void counterOverflows()
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(MAX_TIMESTAMP_MS)};
  auto counter = Uuid7Counter{};
  const auto random =
      fixedRandom(FixedRandomSpec{.high = 0x00, .low = 0x00, .tail = 0x00});
  for (auto index = std::size_t{0}; index <= 4096U; ++index) {
    static_cast<void>(counter.next(
        Uuid7Counter::Dependencies{.clock = clock, .random = random}));
  }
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
  if (scenario == "read-fails") {
    readFails();
    return 0;
  }
  if (scenario == "read-makes-no-progress") {
    readMakesNoProgress();
    return 0;
  }
  if (scenario == "read-overcounts") {
    readOvercounts();
    return 0;
  }
  if (scenario == "read-overcounts-later") {
    readOvercountsLater();
    return 0;
  }
  if (scenario == "counter-overflows") {
    counterOverflows();
    return 0;
  }
  return 2;
}
