#include "measure/measure-counters.hxx"
#include "measure/measure-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <string_view>

namespace
{
using nacar::measure::parseSwitchCount;
using nacar::measure::wakeupDelta;
using nacar::measure::WakeupSample;

constexpr auto STATUS_TEXT =
    std::string_view{"Name:\tnacar-measure-probe\n"
                     "State:\tS (sleeping)\n"
                     "voluntary_ctxt_switches:\t41\n"
                     "nonvoluntary_ctxt_switches:\t2\n"};
}

TEST_CASE("The switch count of a task is its voluntary plus its nonvoluntary "
          "switches")
{
  const auto count = parseSwitchCount(STATUS_TEXT);
  REQUIRE(count.has_value());
  CHECK(*count == 43U);
}

TEST_CASE("The switch count reads the last line without a newline")
{
  const auto count = parseSwitchCount(
      "voluntary_ctxt_switches:\t5\nnonvoluntary_ctxt_switches:\t7");
  REQUIRE(count.has_value());
  CHECK(*count == 12U);
}

TEST_CASE("A status text without both switch fields is a counter failure")
{
  const auto missing = parseSwitchCount("voluntary_ctxt_switches:\t5\n");
  REQUIRE_FALSE(missing.has_value());
  CHECK(nacar::is(missing.error(), nacar::measure_errors::COUNTER_FAILED));
  const auto garbage = parseSwitchCount(
      "voluntary_ctxt_switches:\t5x\nnonvoluntary_ctxt_switches:\t1\n");
  REQUIRE_FALSE(garbage.has_value());
  CHECK(nacar::is(garbage.error(), nacar::measure_errors::COUNTER_FAILED));
  const auto empty = parseSwitchCount(
      "voluntary_ctxt_switches:\nnonvoluntary_ctxt_switches:\t1\n");
  REQUIRE_FALSE(empty.has_value());
}

TEST_CASE(
    "The wakeup delta counts only the switches made after the first sample")
{
  const auto before = WakeupSample{{100U, 10U}, {101U, 4U}};
  const auto after = WakeupSample{{100U, 25U}, {101U, 4U}};
  const auto delta = wakeupDelta(before, after);
  REQUIRE(delta.has_value());
  CHECK(*delta == 15U);
}

TEST_CASE("The wakeup delta counts a task that appears in the window in full")
{
  const auto before = WakeupSample{{100U, 10U}};
  const auto after = WakeupSample{{100U, 10U}, {102U, 3U}};
  const auto delta = wakeupDelta(before, after);
  REQUIRE(delta.has_value());
  CHECK(*delta == 3U);
}

TEST_CASE(
    "The wakeup delta of identical samples is zero, not the absolute count")
{
  const auto sample = WakeupSample{{100U, 812U}, {101U, 9U}};
  const auto delta = wakeupDelta(sample, sample);
  REQUIRE(delta.has_value());
  CHECK(*delta == 0U);
}

TEST_CASE("A counter that goes down during the window is an error")
{
  const auto before = WakeupSample{{100U, 10U}};
  const auto after = WakeupSample{{100U, 9U}};
  const auto delta = wakeupDelta(before, after);
  REQUIRE_FALSE(delta.has_value());
  CHECK(nacar::is(delta.error(), nacar::measure_errors::COUNTER_DECREASED));
}
