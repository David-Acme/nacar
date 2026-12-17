#include "base/time/posix-tz.hxx"
#include "base/time/tzif-time-zone.hxx"
#include "base/time/tzif.hxx"
#include "chrono-time-zone.hxx"

#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <iterator>
#include <nacar/base/time/civil-date.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::Ambiguity;
using nacar::CivilDate;
using nacar::CivilTime;
using nacar::Instant;
using nacar::TimeZone;
using nacar::ToInstantInput;

constexpr std::string_view ZONEINFO_DIR = "/usr/share/zoneinfo/";
constexpr std::int64_t FIRST_SECOND = -2208988800;
constexpr std::int64_t LAST_SECOND = 4102444800;
constexpr std::int64_t SECONDS_PER_DAY = 86400;
constexpr std::int64_t SECONDS_PER_MINUTE = 60;
constexpr std::size_t RANDOM_SAMPLES = 1500;
constexpr std::uint64_t SEED = 20261214;
constexpr std::size_t MINIMUM_INPUTS = 1000000;
constexpr std::array<std::int64_t, 11> NEIGHBOURHOOD = {-86400, -3600, -61,
                                                        -60,    -1,    0,
                                                        1,      60,    61,
                                                        3600,   86400};

std::int64_t floorDivide(std::int64_t value, std::int64_t divisor)
{
  const auto quotient = value / divisor;
  return value % divisor < 0 ? quotient - 1 : quotient;
}

CivilDate dateOfLocal(std::int64_t localSeconds)
{
  const auto days = floorDivide(localSeconds, SECONDS_PER_DAY);
  return CivilDate{
      std::chrono::sys_days{std::chrono::days{static_cast<int>(days)}}};
}

CivilTime timeOfLocal(std::int64_t localSeconds)
{
  const auto secondOfDay =
      localSeconds -
      floorDivide(localSeconds, SECONDS_PER_DAY) * SECONDS_PER_DAY;
  return CivilTime{std::chrono::minutes{secondOfDay / SECONDS_PER_MINUTE}};
}

ToInstantInput inputAt(std::int64_t localSeconds)
{
  return ToInstantInput{.date = dateOfLocal(localSeconds),
                        .time = timeOfLocal(localSeconds),
                        .ambiguity = Ambiguity::earliest};
}

Instant instantAt(std::int64_t utcSeconds)
{
  return nacar::instantFromEpochMs(utcSeconds * 1000);
}

std::int64_t minutesOfDay(const CivilTime& time)
{
  return std::chrono::duration_cast<std::chrono::minutes>(time.hours())
             .count() +
         time.minutes().count();
}

std::vector<std::uint8_t> readFile(const std::string& path)
{
  auto file = std::ifstream{path, std::ios::binary};
  REQUIRE(file.good());
  const auto text = std::string{std::istreambuf_iterator<char>{file},
                                std::istreambuf_iterator<char>{}};
  auto bytes = std::vector<std::uint8_t>{};
  bytes.reserve(text.size());
  for (const auto character : text) {
    bytes.push_back(static_cast<std::uint8_t>(character));
  }
  return bytes;
}

std::vector<std::string> zoneNames()
{
  auto file = std::ifstream{std::string{ZONEINFO_DIR} + "tzdata.zi"};
  REQUIRE(file.good());
  auto names = std::vector<std::string>{};
  for (auto line = std::string{}; std::getline(file, line);) {
    if (line.starts_with("Z ")) {
      const auto end = line.find(' ', 2);
      names.push_back(line.substr(2, end == std::string::npos
                                         ? std::string::npos
                                         : end - 2));
    }
  }
  return names;
}

struct ComparisonSpec
{
  const TimeZone& expected;
  const TimeZone& actual;
  std::string zone;
};

class Comparison
{
public:
  explicit Comparison(ComparisonSpec spec)
      : expected_{spec.expected}, actual_{spec.actual},
        zone_{std::move(spec.zone)}
  {
  }

  void instant(Instant value)
  {
    ++inputs_;
    const auto seconds = nacar::epochMs(value) / 1000;
    if (expected_.offsetAt(value) != actual_.offsetAt(value)) {
      mismatch("offsetAt", seconds);
    }
    if (expected_.dateOf(value) != actual_.dateOf(value)) {
      mismatch("dateOf", seconds);
    }
    if (minutesOfDay(expected_.timeOf(value)) !=
        minutesOfDay(actual_.timeOf(value))) {
      mismatch("timeOf", seconds);
    }
  }

  void local(const ToInstantInput& input)
  {
    ++inputs_;
    const auto day = static_cast<std::int64_t>(
        std::chrono::sys_days{input.date}.time_since_epoch().count());
    for (const auto ambiguity :
         {Ambiguity::earliest, Ambiguity::latest, Ambiguity::reject}) {
      auto query = input;
      query.ambiguity = ambiguity;
      if (expected_.toInstant(query) != actual_.toInstant(query)) {
        mismatch("toInstant", day * 86400);
      }
    }
    if (expected_.startOfDay(input.date) != actual_.startOfDay(input.date)) {
      mismatch("startOfDay", day * 86400);
    }
  }

  std::size_t inputs() const { return inputs_; }

  std::size_t mismatches() const { return mismatches_; }

  const std::string& firstMismatch() const { return firstMismatch_; }

private:
  void mismatch(std::string_view what, std::int64_t seconds)
  {
    ++mismatches_;
    if (firstMismatch_.empty()) {
      firstMismatch_ =
          zone_ + " " + std::string{what} + " at " + std::to_string(seconds);
    }
  }

  const TimeZone& expected_;
  const TimeZone& actual_;
  std::string zone_;
  std::size_t inputs_ = 0;
  std::size_t mismatches_ = 0;
  std::string firstMismatch_;
};

void compareFooterTransitions(Comparison& comparison,
                              const nacar::tz_detail::TzifData& data)
{
  if (!data.footer) {
    return;
  }
  const auto& rule = *data.footer;
  const auto from =
      data.transitionTimes.empty() ? FIRST_SECOND : data.transitionTimes.back();
  for (auto next = nacar::tz_detail::nextTransition(rule, from);
       next && *next <= LAST_SECOND;
       next = nacar::tz_detail::nextTransition(rule, *next)) {
    const auto before =
        nacar::tz_detail::offsetAt(rule, *next - 1).utcOffsetSeconds;
    const auto after = nacar::tz_detail::offsetAt(rule, *next).utcOffsetSeconds;
    for (const auto delta : NEIGHBOURHOOD) {
      comparison.instant(instantAt(*next + delta));
      comparison.local(inputAt(*next + before + delta));
      comparison.local(inputAt(*next + after + delta));
    }
  }
}
}

TEST_CASE("TzifTimeZone matches ChronoTimeZone on every zone of tzdata.zi")
{
  auto seeds = std::seed_seq{SEED};
  auto random = std::mt19937_64{seeds};
  auto instantSeconds =
      std::uniform_int_distribution<std::int64_t>{FIRST_SECOND, LAST_SECOND};
  auto localSeconds =
      std::uniform_int_distribution<std::int64_t>{FIRST_SECOND, LAST_SECOND};
  auto totalInputs = std::size_t{0};
  auto totalMismatches = std::size_t{0};
  auto zonesChecked = std::size_t{0};
  auto firstMismatch = std::string{};

  for (const auto& name : zoneNames()) {
    const auto bytes = readFile(std::string{ZONEINFO_DIR} + name);
    const auto parsed = nacar::tz_detail::parseTzif(bytes);
    REQUIRE(parsed.has_value());
    auto engine = nacar::tz_detail::TzifTimeZone::create(name, bytes);
    REQUIRE(engine.has_value());
    const auto* zone = std::chrono::locate_zone(name);
    REQUIRE(zone != nullptr);
    const auto expected = nacar::test_support::ChronoTimeZone{name, *zone};

    auto comparison = Comparison{
        ComparisonSpec{.expected = expected, .actual = **engine, .zone = name}};
    for (auto sample = std::size_t{0}; sample < RANDOM_SAMPLES; ++sample) {
      comparison.instant(instantAt(instantSeconds(random)));
      comparison.local(inputAt(localSeconds(random)));
    }
    for (const auto transition : parsed->transitionTimes) {
      for (const auto delta : NEIGHBOURHOOD) {
        comparison.instant(instantAt(transition + delta));
        for (const auto& type : parsed->types) {
          comparison.local(inputAt(transition + type.utcOffsetSeconds + delta));
        }
      }
    }
    compareFooterTransitions(comparison, *parsed);
    totalInputs += comparison.inputs();
    totalMismatches += comparison.mismatches();
    if (firstMismatch.empty()) {
      firstMismatch = comparison.firstMismatch();
    }
    ++zonesChecked;
  }

  CHECK(zonesChecked > 0);
  CAPTURE(firstMismatch);
  CHECK(totalMismatches == 0);
  CHECK(totalInputs >= MINIMUM_INPUTS);
}
