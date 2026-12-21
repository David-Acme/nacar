#include "gates/budget-math.hxx"
#include "gates/gate-errors.hxx"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace
{
using nacar::gates::limitOf;
using nacar::gates::mannWhitneyPValue;
using nacar::gates::medianOf;
using nacar::gates::parseCachegrindSummary;
using nacar::gates::parseMetricLines;
using nacar::gates::splitFields;
using nacar::gates::withinLimit;
}

TEST_CASE("The median of an odd count is the middle value")
{
  CHECK(medianOf({5.0}) == 5.0);
  CHECK(medianOf({3.0, 1.0, 2.0}) == 2.0);
}

TEST_CASE("The median of an even count is the mean of the two middle values")
{
  CHECK(medianOf({4.0, 1.0, 3.0, 2.0}) == 2.5);
}

TEST_CASE("The median is not the minimum of the runs")
{
  CHECK(medianOf({1.0, 100.0, 100.0, 100.0, 1.0}) == 100.0);
}

TEST_CASE("The median of no runs is zero, and the gate never asks for it")
{
  CHECK(medianOf({}) == 0.0);
}

TEST_CASE("A margin raises the limit by its percentage of the budget")
{
  CHECK(limitOf(100.0, 20.0) == 120.0);
  CHECK(limitOf(14232.0, 0.0) == 14232.0);
  CHECK(limitOf(8.3, 100.0) == 16.6);
}

TEST_CASE("A value at the limit is within it, and a value above it is not")
{
  CHECK(withinLimit(120.0, 120.0));
  CHECK(withinLimit(119.0, 120.0));
  CHECK_FALSE(withinLimit(121.0, 120.0));
}

TEST_CASE("Fields are split on each separator, empty fields included")
{
  const auto fields = splitFields("a,,b", ',');
  REQUIRE(fields.size() == 3U);
  CHECK(fields[0] == "a");
  CHECK(fields[1].empty());
  CHECK(fields[2] == "b");
}

TEST_CASE("A metric line is read as name, value and unit")
{
  const auto metrics = parseMetricLines(
      "colour-update-ns 1913 ns\nhot-bytes-per-node 88 bytes\n");
  REQUIRE(metrics.has_value());
  REQUIRE(metrics->size() == 2U);
  CHECK((*metrics)[0].name == "colour-update-ns");
  CHECK((*metrics)[0].value == 1913.0);
  CHECK((*metrics)[0].unit == "ns");
  CHECK((*metrics)[1].unit == "bytes");
}

TEST_CASE("Scientific notation and an empty text are accepted")
{
  const auto metrics = parseMetricLines("move 1.11088984e+08 ns\n");
  REQUIRE(metrics.has_value());
  CHECK((*metrics)[0].value == 111088984.0);
  const auto none = parseMetricLines("");
  REQUIRE(none.has_value());
  CHECK(none->empty());
}

TEST_CASE("A metric line with two fields is rejected")
{
  const auto result = parseMetricLines("colour-update-ns 1913\n");
  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::MALFORMED_METRIC));
}

TEST_CASE("A metric line with four fields is rejected")
{
  CHECK_FALSE(parseMetricLines("colour-update-ns 1913 ns extra\n").has_value());
}

TEST_CASE("A metric line whose value is not a number is rejected")
{
  CHECK_FALSE(parseMetricLines("colour-update-ns fast ns\n").has_value());
  CHECK_FALSE(parseMetricLines("colour-update-ns 12ns ns\n").has_value());
}

TEST_CASE(
    "A metric line whose value is negative, infinite or not finite is rejected")
{
  CHECK_FALSE(parseMetricLines("colour-update-ns -1 ns\n").has_value());
  CHECK_FALSE(parseMetricLines("colour-update-ns nan ns\n").has_value());
  CHECK_FALSE(parseMetricLines("colour-update-ns inf ns\n").has_value());
}

TEST_CASE("A metric line with a doubled separator is rejected")
{
  CHECK_FALSE(parseMetricLines("colour-update-ns  1913 ns\n").has_value());
  CHECK_FALSE(parseMetricLines("colour-update-ns 1913 \n").has_value());
}

TEST_CASE("The summary line of a cachegrind output is the instruction count")
{
  const auto count = parseCachegrindSummary(
      "desc: Command: fixture\ncmd: fixture\nevents: Ir\nsummary: 123456789\n");
  REQUIRE(count.has_value());
  CHECK(*count == 123456789U);
}

TEST_CASE("A cachegrind output without a summary line is rejected")
{
  const auto count = parseCachegrindSummary("events: Ir\n");
  REQUIRE_FALSE(count.has_value());
  CHECK(
      nacar::is(count.error(), nacar::gate_errors::CACHEGRIND_SUMMARY_INVALID));
}

TEST_CASE("A summary with text after its number is rejected")
{
  CHECK_FALSE(parseCachegrindSummary("summary: 12x\n").has_value());
}

TEST_CASE("A summary without a number is rejected")
{
  CHECK_FALSE(parseCachegrindSummary("summary:\n").has_value());
  CHECK_FALSE(parseCachegrindSummary("summary: \n").has_value());
}

TEST_CASE("A summary too large for 64 bits is rejected")
{
  CHECK_FALSE(
      parseCachegrindSummary("summary: 99999999999999999999999\n").has_value());
}

TEST_CASE("Two samples that do not overlap have a small two-sided p-value")
{
  const auto p = mannWhitneyPValue({1, 2, 3, 4, 5, 6, 7, 8},
                                   {9, 10, 11, 12, 13, 14, 15, 16});
  REQUIRE(p.has_value());
  CHECK(*p == Catch::Approx(0.0009391057).margin(1e-8).epsilon(0));
}

TEST_CASE("Samples with the same values have a p-value of one")
{
  const auto same =
      mannWhitneyPValue({1, 2, 3, 4, 5, 6, 7, 8}, {1, 2, 3, 4, 5, 6, 7, 8});
  REQUIRE(same.has_value());
  CHECK(*same == Catch::Approx(1.0).margin(1e-12).epsilon(0));
  const auto flat =
      mannWhitneyPValue({5, 5, 5, 5, 5, 5, 5, 5}, {5, 5, 5, 5, 5, 5, 5, 5});
  REQUIRE(flat.has_value());
  CHECK(*flat == Catch::Approx(1.0).margin(1e-12).epsilon(0));
}

TEST_CASE("Tied values share their average rank in the Mann-Whitney test")
{
  const auto p =
      mannWhitneyPValue({1, 2, 2, 3, 3, 3, 4, 5}, {2, 3, 3, 4, 4, 5, 5, 6});
  REQUIRE(p.has_value());
  CHECK(*p == Catch::Approx(0.1187713132).margin(1e-8).epsilon(0));
}

TEST_CASE(
    "The Mann-Whitney p-value does not depend on the order of the samples")
{
  const auto first =
      mannWhitneyPValue({1, 2, 2, 3, 3, 3, 4, 5}, {2, 3, 3, 4, 4, 5, 5, 6});
  const auto second =
      mannWhitneyPValue({2, 3, 3, 4, 4, 5, 5, 6}, {1, 2, 2, 3, 3, 3, 4, 5});
  REQUIRE(first.has_value());
  REQUIRE(second.has_value());
  CHECK(*first == Catch::Approx(*second).margin(1e-12).epsilon(0));
}

TEST_CASE(
    "A Mann-Whitney test with fewer than eight runs on a side is rejected")
{
  const auto p =
      mannWhitneyPValue({1, 2, 3, 4, 5, 6, 7}, {1, 2, 3, 4, 5, 6, 7, 8});
  REQUIRE_FALSE(p.has_value());
  CHECK(nacar::is(p.error(), nacar::gate_errors::TOO_FEW_RUNS));
  CHECK_FALSE(mannWhitneyPValue({1, 2, 3, 4, 5, 6, 7, 8}, {}).has_value());
}
