#include "measure/measure-errors.hxx"
#include "measure/measure-protocol.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <string_view>

namespace
{
using nacar::measure::parseReportRecord;
using nacar::measure::RecordKind;
}

TEST_CASE("A first-frame record carries the frame count it reports")
{
  const auto record = parseReportRecord("first-frame 1");
  REQUIRE(record.has_value());
  CHECK(record->kind == RecordKind::firstFrame);
  CHECK(record->count == 1U);
}

TEST_CASE("A frames record carries the total number of presented frames")
{
  const auto record = parseReportRecord("frames 18446744073709551615");
  REQUIRE(record.has_value());
  CHECK(record->kind == RecordKind::frames);
  CHECK(record->count == 18446744073709551615U);
}

TEST_CASE(
    "A frames record of zero is valid, a first-frame record of zero is not")
{
  const auto zeroFrames = parseReportRecord("frames 0");
  REQUIRE(zeroFrames.has_value());
  CHECK(zeroFrames->count == 0U);
  const auto zeroFirst = parseReportRecord("first-frame 0");
  REQUIRE_FALSE(zeroFirst.has_value());
  CHECK(nacar::is(zeroFirst.error(), nacar::measure_errors::RECORD_MALFORMED));
}

TEST_CASE("A record that the protocol does not define is malformed")
{
  for (const auto line :
       {std::string_view{""}, std::string_view{"first-frame"},
        std::string_view{"first-frame "}, std::string_view{"frames"},
        std::string_view{"first-frame 1x"}, std::string_view{"first-frame +1"},
        std::string_view{"first-frame -1"}, std::string_view{"first-frame 01"},
        std::string_view{"frames 00"}, std::string_view{"frames  1"},
        std::string_view{"first-frame 18446744073709551616"},
        std::string_view{"first-frame 123456789012345678901"},
        std::string_view{"hello"}, std::string_view{"FRAMES 1"}}) {
    const auto record = parseReportRecord(line);
    REQUIRE(!record.has_value());
    CHECK(nacar::is(record.error(), nacar::measure_errors::RECORD_MALFORMED));
  }
}
