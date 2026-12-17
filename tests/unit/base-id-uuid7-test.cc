#include "base/id/uuid7-counter.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/id/id-errors.hxx>
#include <nacar/base/id/uuid7.hxx>
#include <nacar/base/time/clock.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/test/manual-clock.hxx>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_set>
#include <vector>

namespace
{
constexpr std::string_view RFC_TEXT = "017F22E2-79B0-7CC3-98C4-DC0C0C07398F";
constexpr std::string_view RFC_LOWER_TEXT =
    "017f22e2-79b0-7cc3-98c4-dc0c0c07398f";
constexpr std::int64_t RFC_EPOCH_MS = 1645557742000;
constexpr std::int64_t MAX_TIMESTAMP_MS = 281474976710655;
constexpr std::size_t TEXT_LENGTH = 36;

nacar::Uuid7::Bytes rfcBytes()
{
  return nacar::Uuid7::Bytes{0x01, 0x7F, 0x22, 0xE2, 0x79, 0xB0, 0x7C, 0xC3,
                             0x98, 0xC4, 0xDC, 0x0C, 0x0C, 0x07, 0x39, 0x8F};
}

bool isHyphenPosition(std::size_t position)
{
  return position == 8 || position == 13 || position == 18 || position == 23;
}
}

TEST_CASE("parse reads the RFC 9562 example as its bytes and timestamp")
{
  const auto parsed = nacar::Uuid7::parse(RFC_TEXT);

  REQUIRE(parsed.has_value());
  CHECK(parsed->bytes() == rfcBytes());
  CHECK(nacar::epochMs(parsed->timestamp()) == RFC_EPOCH_MS);
}

TEST_CASE("parse reads upper case hexadecimal the same as lower case")
{
  const auto upper = nacar::Uuid7::parse(RFC_TEXT);
  const auto lower = nacar::Uuid7::parse(RFC_LOWER_TEXT);

  REQUIRE(upper.has_value());
  REQUIRE(lower.has_value());
  CHECK(*upper == *lower);
}

TEST_CASE("toString writes the lowercase canonical form of the RFC example")
{
  const auto parsed = nacar::Uuid7::parse(RFC_TEXT);

  REQUIRE(parsed.has_value());
  CHECK(parsed->toString() == RFC_LOWER_TEXT);
}

TEST_CASE("parse rejects a version 4 UUID with NOT_VERSION_7")
{
  const auto parsed =
      nacar::Uuid7::parse("f47ac10b-58cc-4372-a567-0e02b2c3d479");

  REQUIRE(!parsed.has_value());
  CHECK(nacar::is(parsed.error(), nacar::id_errors::NOT_VERSION_7));
}

TEST_CASE("parse rejects text that is not the 8-4-4-4-12 form")
{
  const auto malformed =
      std::array<std::string_view,
                 9>{"",
                    "017f22e2-79b0-7cc3-98c4-dc0c0c0739",
                    "017f22e2-79b0-7cc3-98c4-dc0c0c07398fa",
                    "017f22e279b07cc398c4dc0c0c07398f",
                    "017f22e2-79b0-7cc3-98c4-dc0c0c07398f ",
                    " 017f22e2-79b0-7cc3-98c4-dc0c0c07398f",
                    "urn:uuid:017f22e2-79b0-7cc3-98c4-dc0c0c07398f",
                    "{017f22e2-79b0-7cc3-98c4-dc0c0c07398f}",
                    "017f22e2-79b0-7cc3-98c4-dc0c0c0739\xC3\xA9"};

  for (const auto text : malformed) {
    const auto parsed = nacar::Uuid7::parse(text);
    CHECK(!parsed.has_value());
    CHECK(nacar::is(parsed.error(), nacar::id_errors::INVALID_UUID));
  }
}

TEST_CASE("parse rejects every non hexadecimal character at a digit position")
{
  const auto hostile =
      std::array<char, 9>{'g', 'G', '/', ':', '@', '`', ' ', '+', '\0'};

  for (auto position = std::size_t{0}; position < TEXT_LENGTH; ++position) {
    if (isHyphenPosition(position)) {
      continue;
    }
    for (const auto replacement : hostile) {
      auto text = std::string{RFC_TEXT};
      text[position] = replacement;
      const auto parsed = nacar::Uuid7::parse(text);
      CHECK(!parsed.has_value());
      CHECK(nacar::is(parsed.error(), nacar::id_errors::INVALID_UUID));
    }
  }
}

TEST_CASE("parse rejects a hyphen replaced by any other character")
{
  const auto replacements = std::array<char, 4>{'0', 'a', 'g', ' '};

  for (const auto position : {8, 13, 18, 23}) {
    for (const auto replacement : replacements) {
      auto text = std::string{RFC_TEXT};
      text[static_cast<std::size_t>(position)] = replacement;
      const auto parsed = nacar::Uuid7::parse(text);
      CHECK(!parsed.has_value());
      CHECK(nacar::is(parsed.error(), nacar::id_errors::INVALID_UUID));
    }
  }
}

TEST_CASE("parse accepts every hexadecimal digit at a digit position")
{
  const auto digits = std::string_view{"0123456789abcdefABCDEF"};

  for (const auto digit : digits) {
    auto text = std::string{RFC_TEXT};
    text[0] = digit;
    const auto parsed = nacar::Uuid7::parse(text);

    REQUIRE(parsed.has_value());
    const auto lowered = parsed->toString();
    CHECK(lowered[0] == static_cast<char>(digit >= 'A' && digit <= 'F'
                                              ? digit - 'A' + 'a'
                                              : digit));
  }
}

TEST_CASE("fromBytes accepts only version 7 and reports other versions")
{
  for (auto version = 0U; version < 16U; ++version) {
    auto bytes = rfcBytes();
    bytes[6] = static_cast<std::uint8_t>((version << 4U) | 0x0CU);
    const auto result = nacar::Uuid7::fromBytes(bytes);

    if (version == 7U) {
      CHECK(result.has_value());
    }
    else {
      REQUIRE(!result.has_value());
      CHECK(nacar::is(result.error(), nacar::id_errors::NOT_VERSION_7));
    }
  }
}

TEST_CASE("fromBytes accepts only the RFC 9562 variant 0b10")
{
  for (auto octet = 0U; octet < 256U; ++octet) {
    auto bytes = rfcBytes();
    bytes[8] = static_cast<std::uint8_t>(octet);
    const auto result = nacar::Uuid7::fromBytes(bytes);

    if ((octet >> 6U) == 0b10U) {
      CHECK(result.has_value());
    }
    else {
      REQUIRE(!result.has_value());
      CHECK(nacar::is(result.error(), nacar::id_errors::INVALID_UUID));
    }
  }
}

TEST_CASE("fromBytes checks the version before the variant")
{
  auto bytes = rfcBytes();
  bytes[6] = 0x40;
  bytes[8] = 0x00;
  const auto result = nacar::Uuid7::fromBytes(bytes);

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::id_errors::NOT_VERSION_7));
}

TEST_CASE("fromBytes and parse produce the same id for the RFC example")
{
  const auto fromBytes = nacar::Uuid7::fromBytes(rfcBytes());
  const auto parsed = nacar::Uuid7::parse(RFC_TEXT);

  REQUIRE(fromBytes.has_value());
  REQUIRE(parsed.has_value());
  CHECK(*fromBytes == *parsed);
}

TEST_CASE("timestamp reads the 48 bit millisecond field at both extremes")
{
  auto zero = rfcBytes();
  zero.fill(0x00);
  zero[6] = 0x70;
  zero[8] = 0x80;
  auto maximum = rfcBytes();
  maximum.fill(0xFF);
  maximum[6] = 0x7F;
  maximum[8] = 0xBF;

  const auto earliest = nacar::Uuid7::fromBytes(zero);
  const auto latest = nacar::Uuid7::fromBytes(maximum);

  REQUIRE(earliest.has_value());
  REQUIRE(latest.has_value());
  CHECK(nacar::epochMs(earliest->timestamp()) == 0);
  CHECK(nacar::epochMs(latest->timestamp()) == MAX_TIMESTAMP_MS);
}

TEST_CASE("toString writes all zero and all one fields in canonical form")
{
  auto zero = rfcBytes();
  zero.fill(0x00);
  zero[6] = 0x70;
  zero[8] = 0x80;
  auto ones = rfcBytes();
  ones.fill(0xFF);
  ones[6] = 0x7F;
  ones[8] = 0xBF;

  const auto earliest = nacar::Uuid7::fromBytes(zero);
  const auto latest = nacar::Uuid7::fromBytes(ones);

  REQUIRE(earliest.has_value());
  REQUIRE(latest.has_value());
  CHECK(earliest->toString() == "00000000-0000-7000-8000-000000000000");
  CHECK(latest->toString() == "ffffffff-ffff-7fff-bfff-ffffffffffff");
}

TEST_CASE("ids sort by timestamp, then by counter, then by random bits")
{
  const auto base = nacar::Uuid7::fromBytes(rfcBytes());
  auto laterTime = rfcBytes();
  laterTime[5] = 0xB1;
  auto laterCounter = rfcBytes();
  laterCounter[7] = 0xC4;
  auto laterRandom = rfcBytes();
  laterRandom[15] = 0x90;

  REQUIRE(base.has_value());
  const auto timeLater = nacar::Uuid7::fromBytes(laterTime);
  const auto counterLater = nacar::Uuid7::fromBytes(laterCounter);
  const auto randomLater = nacar::Uuid7::fromBytes(laterRandom);

  REQUIRE(timeLater.has_value());
  REQUIRE(counterLater.has_value());
  REQUIRE(randomLater.has_value());
  CHECK(*base < *timeLater);
  CHECK(*base < *counterLater);
  CHECK(*base < *randomLater);
  CHECK(*timeLater > *counterLater);
  CHECK(*base == *base);
  CHECK(*base != *timeLater);
}

TEST_CASE("equal ids hash equally and changing any byte changes the hash")
{
  const auto original = nacar::Uuid7::fromBytes(rfcBytes());
  const auto same = nacar::Uuid7::parse(RFC_TEXT);
  REQUIRE(original.has_value());
  REQUIRE(same.has_value());

  const auto hasher = std::hash<nacar::Uuid7>{};
  CHECK(hasher(*original) == hasher(*same));

  auto altered = rfcBytes();
  for (auto& octet : altered) {
    octet = static_cast<std::uint8_t>(octet ^ 0x01U);
    const auto flipped = nacar::Uuid7::fromBytes(altered);

    REQUIRE(flipped.has_value());
    CHECK(hasher(*flipped) != hasher(*original));
    octet = static_cast<std::uint8_t>(octet ^ 0x01U);
  }
}

namespace
{
using nacar::id_detail::RandomFill;
using nacar::id_detail::Uuid7Counter;

constexpr std::uint64_t SPLITMIX_GAMMA = 0x9E3779B97F4A7C15U;
constexpr std::uint64_t SPLITMIX_MIX_ONE = 0xBF58476D1CE4E5B9U;
constexpr std::uint64_t SPLITMIX_MIX_TWO = 0x94D049BB133111EBU;

class SplitMix
{
public:
  explicit SplitMix(std::uint64_t seed) : state_{seed} {}

  std::uint64_t next()
  {
    state_ += SPLITMIX_GAMMA;
    auto mixed = state_;
    mixed = (mixed ^ (mixed >> 30U)) * SPLITMIX_MIX_ONE;
    mixed = (mixed ^ (mixed >> 27U)) * SPLITMIX_MIX_TWO;
    return mixed ^ (mixed >> 31U);
  }

private:
  std::uint64_t state_;
};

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

struct NextIdSpec
{
  Uuid7Counter& counter;
  const nacar::Clock& clock;
  const RandomFill& random;
};

nacar::Uuid7 nextId(NextIdSpec spec)
{
  const auto octets = spec.counter.next(
      Uuid7Counter::Dependencies{.clock = spec.clock, .random = spec.random});
  const auto id = nacar::Uuid7::fromBytes(octets);
  REQUIRE(id.has_value());
  return *id;
}

std::size_t counterOf(const nacar::Uuid7& id)
{
  const auto& octets = id.bytes();
  return ((static_cast<std::size_t>(octets[6]) & 0x0FU) << 8U) |
         static_cast<std::size_t>(octets[7]);
}

std::int64_t msOf(const nacar::Uuid7& id)
{
  return nacar::epochMs(id.timestamp());
}
}

TEST_CASE(
    "generated ids carry the clock timestamp and the version and variant bits")
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};
  auto counter = Uuid7Counter{};

  const auto id =
      nextId(NextIdSpec{.counter = counter,
                        .clock = clock,
                        .random = fixedRandom(FixedRandomSpec{.high = 0x00,
                                                              .low = 0x00,
                                                              .tail = 0xFF})});

  CHECK(msOf(id) == RFC_EPOCH_MS);
  CHECK((id.bytes()[6] >> 4U) == 7);
  CHECK((id.bytes()[8] >> 6U) == 0b10);
}

TEST_CASE("generated ids follow the RFC 9562 layout for a known seed")
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};
  auto counter = Uuid7Counter{};

  const auto id =
      nextId(NextIdSpec{.counter = counter,
                        .clock = clock,
                        .random = fixedRandom(FixedRandomSpec{.high = 0x07,
                                                              .low = 0xFE,
                                                              .tail = 0xFF})});

  CHECK(id.toString() == "017f22e2-79b0-77fe-bfff-ffffffffffff");
}

TEST_CASE("generated ids copy the seven tail bytes in order after the variant "
          "bits")
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};
  auto counter = Uuid7Counter{};
  const RandomFill random = [](std::span<std::uint8_t> bytes) {
    constexpr auto PATTERN =
        std::array<std::uint8_t, 10>{0x07, 0xFE, 0xFF, 0x01, 0x02,
                                     0x03, 0x04, 0x05, 0x06, 0x07};
    std::ranges::copy(PATTERN, bytes.begin());
  };

  const auto id =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});

  CHECK(id.toString() == "017f22e2-79b0-77fe-bf01-020304050607");
}

TEST_CASE("the counter seed clears its top bit so a new millisecond starts "
          "below 0x800")
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};
  auto highest = Uuid7Counter{};
  auto wrapped = Uuid7Counter{};

  CHECK(counterOf(nextId(NextIdSpec{.counter = highest,
                                    .clock = clock,
                                    .random = fixedRandom(
                                        FixedRandomSpec{.high = 0xFF,
                                                        .low = 0xFF,
                                                        .tail = 0x00})})) ==
        0x7FF);
  CHECK(counterOf(nextId(NextIdSpec{.counter = wrapped,
                                    .clock = clock,
                                    .random = fixedRandom(
                                        FixedRandomSpec{.high = 0x08,
                                                        .low = 0x00,
                                                        .tail = 0x00})})) ==
        0x000);
}

TEST_CASE("a frozen clock issues strictly increasing ids and advances the "
          "timestamp after the counter overflows")
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};
  auto counter = Uuid7Counter{};
  const auto random =
      fixedRandom(FixedRandomSpec{.high = 0x00, .low = 0x00, .tail = 0x55});

  auto previous =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});
  CHECK(msOf(previous) == RFC_EPOCH_MS);
  CHECK(counterOf(previous) == 0);
  for (auto index = std::size_t{1}; index < 10000; ++index) {
    const auto current = nextId(
        NextIdSpec{.counter = counter, .clock = clock, .random = random});
    const auto expectedMs =
        RFC_EPOCH_MS + static_cast<std::int64_t>(index / 4096U);
    CHECK(previous < current);
    CHECK(msOf(current) == expectedMs);
    CHECK(counterOf(current) == index % 4096U);
    previous = current;
  }
}

TEST_CASE("a seed of 0x7FF overflows after the 2049 values left in its "
          "millisecond")
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};
  auto counter = Uuid7Counter{};
  const auto random =
      fixedRandom(FixedRandomSpec{.high = 0x07, .low = 0xFF, .tail = 0x00});

  for (auto value = std::size_t{0x7FF}; value <= 0xFFF; ++value) {
    const auto id = nextId(
        NextIdSpec{.counter = counter, .clock = clock, .random = random});
    CHECK(msOf(id) == RFC_EPOCH_MS);
    CHECK(counterOf(id) == value);
  }
  const auto overflowed =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});
  CHECK(msOf(overflowed) == RFC_EPOCH_MS + 1);
  CHECK(counterOf(overflowed) == 0x7FF);
}

TEST_CASE("a clock moving backwards keeps the last timestamp and still "
          "increases")
{
  auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS + 100)};
  auto counter = Uuid7Counter{};
  const auto random =
      fixedRandom(FixedRandomSpec{.high = 0x00, .low = 0x10, .tail = 0x00});

  const auto first =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});
  clock.advance(nacar::Duration{-150});
  const auto second =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});
  clock.advance(nacar::Duration{200});
  const auto third =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});

  CHECK(msOf(first) == RFC_EPOCH_MS + 100);
  CHECK(first < second);
  CHECK(msOf(second) == RFC_EPOCH_MS + 100);
  CHECK(second < third);
  CHECK(msOf(third) == RFC_EPOCH_MS + 150);
}

TEST_CASE("a clock moving backwards after an overflow keeps the advanced "
          "timestamp")
{
  const auto start =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};
  auto clock = start;
  auto counter = Uuid7Counter{};
  const auto random =
      fixedRandom(FixedRandomSpec{.high = 0x00, .low = 0x00, .tail = 0x00});

  for (auto index = std::size_t{0}; index < 4096U; ++index) {
    static_cast<void>(nextId(
        NextIdSpec{.counter = counter, .clock = clock, .random = random}));
  }
  const auto overflowed =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});
  clock.advance(nacar::Duration{-20});
  const auto afterBackwards =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});

  CHECK(msOf(overflowed) == RFC_EPOCH_MS + 1);
  CHECK(counterOf(overflowed) == 0);
  CHECK(overflowed < afterBackwards);
  CHECK(msOf(afterBackwards) == RFC_EPOCH_MS + 1);
  CHECK(counterOf(afterBackwards) == 1);
}

TEST_CASE("a clock jumping forward after an overflow starts a fresh "
          "millisecond")
{
  auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};
  auto counter = Uuid7Counter{};
  const auto random =
      fixedRandom(FixedRandomSpec{.high = 0x00, .low = 0x00, .tail = 0x00});

  for (auto index = std::size_t{0}; index < 4097U; ++index) {
    static_cast<void>(nextId(
        NextIdSpec{.counter = counter, .clock = clock, .random = random}));
  }
  clock.advance(nacar::Duration{10});
  const auto jumped =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});

  CHECK(msOf(jumped) == RFC_EPOCH_MS + 10);
  CHECK(counterOf(jumped) == 0);
}

TEST_CASE("a clock before 1970 issues timestamp zero and keeps ids increasing")
{
  auto clock = nacar::test::ManualClock{nacar::instantFromEpochMs(-5)};
  auto counter = Uuid7Counter{};
  const auto random =
      fixedRandom(FixedRandomSpec{.high = 0x00, .low = 0x00, .tail = 0x00});

  const auto first =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});
  clock.advance(nacar::Duration{-1});
  const auto second =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});

  CHECK(msOf(first) == 0);
  CHECK(msOf(second) == 0);
  CHECK(first < second);
}

TEST_CASE("a clock exactly one millisecond before 1970 issues timestamp zero")
{
  const auto clock = nacar::test::ManualClock{nacar::instantFromEpochMs(-1)};
  auto counter = Uuid7Counter{};

  const auto id =
      nextId(NextIdSpec{.counter = counter,
                        .clock = clock,
                        .random = fixedRandom(FixedRandomSpec{.high = 0x00,
                                                              .low = 0x00,
                                                              .tail = 0x00})});

  CHECK(msOf(id) == 0);
}

TEST_CASE("a clock exactly one millisecond past the 48 bit range saturates at "
          "the maximum timestamp")
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(MAX_TIMESTAMP_MS + 1)};
  auto counter = Uuid7Counter{};

  const auto id =
      nextId(NextIdSpec{.counter = counter,
                        .clock = clock,
                        .random = fixedRandom(FixedRandomSpec{.high = 0x00,
                                                              .low = 0x00,
                                                              .tail = 0x00})});

  CHECK(msOf(id) == MAX_TIMESTAMP_MS);
}

TEST_CASE("a clock beyond the 48 bit range saturates at the maximum "
          "timestamp")
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(MAX_TIMESTAMP_MS + 6)};
  auto counter = Uuid7Counter{};
  const auto random =
      fixedRandom(FixedRandomSpec{.high = 0x00, .low = 0x00, .tail = 0x00});

  const auto first =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});
  const auto second =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});

  CHECK(msOf(first) == MAX_TIMESTAMP_MS);
  CHECK(msOf(second) == MAX_TIMESTAMP_MS);
  CHECK(first < second);
}

TEST_CASE("every generated id keeps version 7 and the RFC variant while the "
          "clock wanders")
{
  auto engine = SplitMix{20261214U};
  auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};
  auto counter = Uuid7Counter{};
  const auto random = [&engine](std::span<std::uint8_t> bytes) {
    for (auto& octet : bytes) {
      octet = static_cast<std::uint8_t>(engine.next());
    }
  };

  auto previous =
      nextId(NextIdSpec{.counter = counter, .clock = clock, .random = random});
  for (auto index = 0; index < 20000; ++index) {
    const auto step = static_cast<std::int64_t>(engine.next() % 9U) - 3;
    clock.advance(nacar::Duration{step});
    const auto current = nextId(
        NextIdSpec{.counter = counter, .clock = clock, .random = random});
    CHECK(previous < current);
    CHECK((current.bytes()[6] >> 4U) == 7);
    CHECK((current.bytes()[8] >> 6U) == 0b10);
    previous = current;
  }
}

TEST_CASE("generate returns ids that are ordered and not before the clock")
{
  const auto clock =
      nacar::test::ManualClock{nacar::instantFromEpochMs(RFC_EPOCH_MS)};

  const auto first = nacar::Uuid7::generate(clock);
  const auto second = nacar::Uuid7::generate(clock);

  CHECK(first < second);
  CHECK(msOf(first) >= RFC_EPOCH_MS);
  CHECK((first.bytes()[6] >> 4U) == 7);
  CHECK((first.bytes()[8] >> 6U) == 0b10);
  const auto parsed = nacar::Uuid7::parse(first.toString());
  REQUIRE(parsed.has_value());
  CHECK(*parsed == first);
}

TEST_CASE("ids generated by eight threads are unique and ordered within each "
          "thread")
{
  constexpr auto THREADS = std::size_t{8};
  constexpr auto IDS_PER_THREAD = std::size_t{10000};
  const auto clock = nacar::SystemClock{};
  auto perThread = std::vector<std::vector<nacar::Uuid7>>(THREADS);
  {
    auto workers = std::vector<std::jthread>{};
    for (auto index = std::size_t{0}; index < THREADS; ++index) {
      workers.emplace_back([&clock, &perThread, index] {
        auto& ids = perThread[index];
        ids.reserve(IDS_PER_THREAD);
        for (auto step = std::size_t{0}; step < IDS_PER_THREAD; ++step) {
          ids.push_back(nacar::Uuid7::generate(clock));
        }
      });
    }
  }

  auto everyId = std::vector<nacar::Uuid7>{};
  for (const auto& ids : perThread) {
    CHECK(std::ranges::adjacent_find(ids, std::ranges::greater_equal{}) ==
          ids.end());
    everyId.insert(everyId.end(), ids.begin(), ids.end());
  }
  CHECK(everyId.size() == THREADS * IDS_PER_THREAD);
  const auto unique =
      std::unordered_set<nacar::Uuid7>(everyId.begin(), everyId.end());
  CHECK(unique.size() == everyId.size());
}
