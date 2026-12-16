#include "gates/budget-math.hxx"
#include "gates/gate-errors.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace
{
using nacar::gates::limitOf;
using nacar::gates::medianOf;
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
