#include "base/time/posix-tz.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <optional>
#include <string>
#include <string_view>

using nacar::tz_detail::nextTransition;
using nacar::tz_detail::offsetAt;
using nacar::tz_detail::parsePosixTz;
using nacar::tz_detail::PosixTzRule;
using nacar::tz_detail::ZoneOffset;

namespace
{
constexpr std::int64_t GREGORIAN_CYCLE_SECONDS = 146097LL * 86400;
constexpr std::int64_t FIRST_SECOND_OF_1900 = -2208988800;
constexpr std::int64_t FIRST_SECOND_OF_2100 = 4102444800;
constexpr std::int32_t NEW_YORK_STANDARD = -18000;
constexpr std::int32_t NEW_YORK_DAYLIGHT = -14400;

struct ChangeCase
{
  std::string_view at;
  std::int32_t before;
  std::int32_t after;
  bool afterIsDst;
};

std::int64_t secondsOf(std::string_view text)
{
  const auto instant = nacar::parseInstant(text);
  REQUIRE(instant.has_value());
  return nacar::epochMs(*instant) / 1000;
}

PosixTzRule ruleOf(std::string_view text)
{
  const auto rule = parsePosixTz(text);
  REQUIRE(rule.has_value());
  return *rule;
}

std::int32_t daylightOffsetOf(const PosixTzRule& rule)
{
  if (!rule.dst) {
    return 0;
  }
  return rule.dst->dstUtcOffsetSeconds;
}

bool sameOffset(ZoneOffset left, ZoneOffset right)
{
  return left.utcOffsetSeconds == right.utcOffsetSeconds &&
         left.isDst == right.isDst;
}

void checkChange(const PosixTzRule& rule, const ChangeCase& change)
{
  const auto at = secondsOf(change.at);
  CHECK(offsetAt(rule, at - 1).utcOffsetSeconds == change.before);
  CHECK(offsetAt(rule, at).utcOffsetSeconds == change.after);
  CHECK(offsetAt(rule, at).isDst == change.afterIsDst);
  CHECK(offsetAt(rule, at + 1).utcOffsetSeconds == change.after);
  CHECK(nextTransition(rule, at - 1) == at);
  CHECK(nextTransition(rule, at) != at);
}

void checkChanges(std::string_view text,
                  std::initializer_list<ChangeCase> changes)
{
  const auto rule = ruleOf(text);
  for (const auto& change : changes) {
    checkChange(rule, change);
  }
}

void checkRejected(std::string_view text)
{
  const auto rule = parsePosixTz(text);
  CHECK(!rule.has_value());
  if (!rule) {
    CHECK(nacar::is(rule.error(), nacar::time_errors::INVALID_TZ_RULE));
  }
}
}

TEST_CASE("a rule without daylight saving has one fixed offset")
{
  const auto utc = ruleOf("UTC0");
  const auto tehran = ruleOf("<+0330>-3:30");
  for (const auto instant : {FIRST_SECOND_OF_1900, std::int64_t{0},
                             secondsOf("2024-07-01T00:00:00Z")}) {
    CHECK(sameOffset(offsetAt(utc, instant), ZoneOffset{0, false}));
    CHECK(sameOffset(offsetAt(tehran, instant), ZoneOffset{12600, false}));
  }
  CHECK(!nextTransition(utc, 0).has_value());
  CHECK(!nextTransition(tehran, secondsOf("2024-07-01T00:00:00Z")).has_value());
}

TEST_CASE("parsePosixTz reads the POSIX sign convention and the defaults")
{
  CHECK(ruleOf("EST5").standardUtcOffsetSeconds == NEW_YORK_STANDARD);
  CHECK(ruleOf("<+03>-3").standardUtcOffsetSeconds == 10800);
  CHECK(ruleOf("UTC0").standardUtcOffsetSeconds == 0);
  CHECK(ruleOf("EST+5:30:15").standardUtcOffsetSeconds == -19815);
  CHECK(ruleOf("<+0330>-3:30").standardUtcOffsetSeconds == 12600);
  CHECK(!ruleOf("EST5").dst.has_value());

  CHECK(daylightOffsetOf(ruleOf("EST5EDT")) == NEW_YORK_DAYLIGHT);
  CHECK(daylightOffsetOf(ruleOf("EST5EDT4:30,M3.2.0,M11.1.0")) == -16200);
  CHECK(daylightOffsetOf(ruleOf("AEST-10AEDT")) == 39600);
}

TEST_CASE("parsePosixTz accepts the footers of common zones")
{
  for (const auto* text :
       {"EST5EDT,M3.2.0,M11.1.0", "GMT0BST,M3.5.0/1,M10.5.0",
        "AEST-10AEDT,M10.1.0,M4.1.0/3", "<-04>4<-03>,M9.1.6/24,M4.1.6/24",
        "<+1245>-12:45<+1345>,M9.5.0/2:45,M4.1.0/3:45", "<+0330>-3:30",
        "<+00>0<+02>-2,M3.5.0/1,M10.5.0/3", "<-03>3"}) {
    CHECK(parsePosixTz(text).has_value());
  }
}

TEST_CASE("parsePosixTz reads quoted names and transition hours up to 167")
{
  CHECK(parsePosixTz("<-03>3<-02>,M3.5.0/-2,M10.5.0/-1").has_value());
  CHECK(parsePosixTz("EST5EDT,M3.2.0/167,M11.1.0").has_value());
  CHECK(parsePosixTz("EST5EDT,M3.2.0/-167,M11.1.0").has_value());
  CHECK(parsePosixTz("EST5EDT,M3.2.0/167:59:59,M11.1.0").has_value());
  CHECK(parsePosixTz("<EST>5<EDT>,M3.2.0,M11.1.0").has_value());
}

TEST_CASE("parsePosixTz rejects malformed rules with its error code")
{
  for (const auto* text : {"",
                           "5",
                           "E5",
                           "EST",
                           "EST+",
                           "EST25",
                           "EST5:60",
                           "EST5:30:60",
                           "EST5:",
                           "EST5.5",
                           "EST5EDT4:60,M3.2.0,M11.1.0",
                           "<+0>5",
                           "<+03 >-3",
                           "<+03-3",
                           "<>5",
                           "1234",
                           ":EST5",
                           "EST5 EDT",
                           "EST5EDT/2,M3.2.0,M11.1.0",
                           "EST5EDT,",
                           "EST5EDT,M3.2.0",
                           "EST5EDT,M3.2.0,",
                           "EST5EDT,M3.2.0,M11.1.0,",
                           "EST5EDT,M3.2.0,M11.1.0x",
                           "EST5EDT,M3.2.0 ,M11.1.0",
                           "EST5EDT4,M3.2.0,M11.1.0,X",
                           "EST5EDT4X,M3.2.0,M11.1.0",
                           "EST5EDT,M3x2.0,M11.1.0",
                           "EST{5",
                           "EST[5",
                           "EST5EDT,M13.1.0,M1.1.0",
                           "EST5EDT,M0.1.0,M1.1.0",
                           "EST5EDT,M3.0.0,M1.1.0",
                           "EST5EDT,M3.6.0,M1.1.0",
                           "EST5EDT,M3.1.7,M1.1.0",
                           "EST5EDT,M3.2,M11.1.0",
                           "EST5EDT,M,M1.1.0",
                           "EST5EDT,J,J1",
                           "EST5EDT,J0,J365",
                           "EST5EDT,J366,J1",
                           "EST5EDT,366,J1",
                           "EST5EDT,M3.2.0/168,M11.1.0",
                           "EST5EDT,M3.2.0/,M11.1.0",
                           "EST5EDT,M3.2.0/-,M11.1.0",
                           "EST5EDT,M3.2.0/2:60,M11.1.0",
                           "EST5EDT,M3.2.0/2:00:60,M11.1.0",
                           "EST5EDT,M3.2.0,M11.1.0/1/2"}) {
    checkRejected(text);
  }
}

TEST_CASE("parsePosixTz rejects a NUL byte anywhere in the rule")
{
  checkRejected(std::string("EST5") + '\0');
  checkRejected(std::string("EST5EDT") + '\0' + ",M3.2.0,M11.1.0");
}

TEST_CASE("parsePosixTz limits names to 255 characters and requires three")
{
  CHECK(parsePosixTz(std::string(255, 'A') + "5").has_value());
  checkRejected(std::string(256, 'A') + "5");
  CHECK(parsePosixTz("<" + std::string(255, '+') + ">5").has_value());
  CHECK(parsePosixTz("<" + std::string(255, 'A') + ">5").has_value());
  checkRejected("<" + std::string(256, 'A') + ">5");
  checkRejected("AB5");
  checkRejected("<AB>5");
}

TEST_CASE("A DST name without a rule uses the second Sunday of March and the "
          "first Sunday of November")
{
  checkChanges("ABC5DEF", {{.at = "2000-03-12T07:00:00Z",
                            .before = -18000,
                            .after = -14400,
                            .afterIsDst = true},
                           {.at = "2000-11-05T06:00:00Z",
                            .before = -14400,
                            .after = -18000,
                            .afterIsDst = false}});
}

TEST_CASE("America/New_York changes at its transitions in 2010, 2024 and 2040")
{
  checkChanges("EST5EDT,M3.2.0,M11.1.0", {{.at = "2010-03-14T07:00:00Z",
                                           .before = -18000,
                                           .after = -14400,
                                           .afterIsDst = true},
                                          {.at = "2010-11-07T06:00:00Z",
                                           .before = -14400,
                                           .after = -18000,
                                           .afterIsDst = false},
                                          {.at = "2024-03-10T07:00:00Z",
                                           .before = -18000,
                                           .after = -14400,
                                           .afterIsDst = true},
                                          {.at = "2024-11-03T06:00:00Z",
                                           .before = -14400,
                                           .after = -18000,
                                           .afterIsDst = false},
                                          {.at = "2040-03-11T07:00:00Z",
                                           .before = -18000,
                                           .after = -14400,
                                           .afterIsDst = true},
                                          {.at = "2040-11-04T06:00:00Z",
                                           .before = -14400,
                                           .after = -18000,
                                           .afterIsDst = false}});
}

TEST_CASE("Europe/London changes at its transitions in 2010, 2024 and 2040")
{
  checkChanges("GMT0BST,M3.5.0/1,M10.5.0", {{.at = "2010-03-28T01:00:00Z",
                                             .before = 0,
                                             .after = 3600,
                                             .afterIsDst = true},
                                            {.at = "2010-10-31T01:00:00Z",
                                             .before = 3600,
                                             .after = 0,
                                             .afterIsDst = false},
                                            {.at = "2024-03-31T01:00:00Z",
                                             .before = 0,
                                             .after = 3600,
                                             .afterIsDst = true},
                                            {.at = "2024-10-27T01:00:00Z",
                                             .before = 3600,
                                             .after = 0,
                                             .afterIsDst = false},
                                            {.at = "2040-03-25T01:00:00Z",
                                             .before = 0,
                                             .after = 3600,
                                             .afterIsDst = true},
                                            {.at = "2040-10-28T01:00:00Z",
                                             .before = 3600,
                                             .after = 0,
                                             .afterIsDst = false}});
}

TEST_CASE(
    "Australia/Sydney changes with daylight saving that starts in October")
{
  checkChanges("AEST-10AEDT,M10.1.0,M4.1.0/3", {{.at = "2010-04-03T16:00:00Z",
                                                 .before = 39600,
                                                 .after = 36000,
                                                 .afterIsDst = false},
                                                {.at = "2010-10-02T16:00:00Z",
                                                 .before = 36000,
                                                 .after = 39600,
                                                 .afterIsDst = true},
                                                {.at = "2024-04-06T16:00:00Z",
                                                 .before = 39600,
                                                 .after = 36000,
                                                 .afterIsDst = false},
                                                {.at = "2024-10-05T16:00:00Z",
                                                 .before = 36000,
                                                 .after = 39600,
                                                 .afterIsDst = true},
                                                {.at = "2040-03-31T16:00:00Z",
                                                 .before = 39600,
                                                 .after = 36000,
                                                 .afterIsDst = false},
                                                {.at = "2040-10-06T16:00:00Z",
                                                 .before = 36000,
                                                 .after = 39600,
                                                 .afterIsDst = true}});
}

TEST_CASE("America/Santiago changes across the year end and keeps daylight "
          "time in January")
{
  checkChanges("<-04>4<-03>,M9.1.6/24,M4.1.6/24",
               {{.at = "2010-04-04T03:00:00Z",
                 .before = -10800,
                 .after = -14400,
                 .afterIsDst = false},
                {.at = "2010-09-05T04:00:00Z",
                 .before = -14400,
                 .after = -10800,
                 .afterIsDst = true},
                {.at = "2024-04-07T03:00:00Z",
                 .before = -10800,
                 .after = -14400,
                 .afterIsDst = false},
                {.at = "2024-09-08T04:00:00Z",
                 .before = -14400,
                 .after = -10800,
                 .afterIsDst = true},
                {.at = "2040-04-08T03:00:00Z",
                 .before = -10800,
                 .after = -14400,
                 .afterIsDst = false},
                {.at = "2040-09-02T04:00:00Z",
                 .before = -14400,
                 .after = -10800,
                 .afterIsDst = true}});
  const auto santiago = ruleOf("<-04>4<-03>,M9.1.6/24,M4.1.6/24");
  CHECK(sameOffset(offsetAt(santiago, secondsOf("2024-01-15T12:00:00Z")),
                   ZoneOffset{-10800, true}));
  CHECK(sameOffset(offsetAt(santiago, secondsOf("2024-06-15T12:00:00Z")),
                   ZoneOffset{-14400, false}));
}

TEST_CASE("Pacific/Chatham changes between 45-minute offsets")
{
  checkChanges("<+1245>-12:45<+1345>,M9.5.0/2:45,M4.1.0/3:45",
               {{.at = "2010-04-03T14:00:00Z",
                 .before = 49500,
                 .after = 45900,
                 .afterIsDst = false},
                {.at = "2010-09-25T14:00:00Z",
                 .before = 45900,
                 .after = 49500,
                 .afterIsDst = true},
                {.at = "2024-04-06T14:00:00Z",
                 .before = 49500,
                 .after = 45900,
                 .afterIsDst = false},
                {.at = "2024-09-28T14:00:00Z",
                 .before = 45900,
                 .after = 49500,
                 .afterIsDst = true},
                {.at = "2040-03-31T14:00:00Z",
                 .before = 49500,
                 .after = 45900,
                 .afterIsDst = false},
                {.at = "2040-09-29T14:00:00Z",
                 .before = 45900,
                 .after = 49500,
                 .afterIsDst = true}});
}

TEST_CASE("permanent and all-year daylight saving never change offset")
{
  for (const auto* text : {"EST5EDT,0/0,J365/25", "XXX3EDT4,0/0,J365/23"}) {
    const auto rule = ruleOf(text);
    for (const auto instant :
         {FIRST_SECOND_OF_1900, secondsOf("2024-01-01T00:00:00Z"),
          secondsOf("2024-07-01T12:00:00Z"), FIRST_SECOND_OF_2100}) {
      CHECK(sameOffset(offsetAt(rule, instant), ZoneOffset{-14400, true}));
    }
    CHECK(!nextTransition(rule, FIRST_SECOND_OF_1900).has_value());
  }
}

TEST_CASE("daylight saving equal to standard time keeps the offset")
{
  const auto rule = ruleOf("XXX5YYY5,M3.2.0,M11.1.0");
  for (const auto instant :
       {secondsOf("2024-03-15T12:00:00Z"), secondsOf("2024-12-15T12:00:00Z")}) {
    CHECK(offsetAt(rule, instant).utcOffsetSeconds == -18000);
  }
  CHECK(!nextTransition(rule, FIRST_SECOND_OF_1900).has_value());
}

TEST_CASE("parsePosixTz accepts lowercase letters in unquoted names")
{
  const auto rule = ruleOf("est5edt,M3.2.0,M11.1.0");
  CHECK(sameOffset(offsetAt(rule, secondsOf("2024-01-15T12:00:00Z")),
                   ZoneOffset{NEW_YORK_STANDARD, false}));
  CHECK(sameOffset(offsetAt(rule, secondsOf("2024-07-15T12:00:00Z")),
                   ZoneOffset{NEW_YORK_DAYLIGHT, true}));
}

TEST_CASE("nextTransition finds a change in the last ten days of a year")
{
  checkChanges("EST5EDT,M3.2.0,J360/2", {{.at = "2024-12-26T06:00:00Z",
                                          .before = NEW_YORK_DAYLIGHT,
                                          .after = NEW_YORK_STANDARD,
                                          .afterIsDst = false}});
}

TEST_CASE("a day number counts February 29 only when it is zero based")
{
  checkChanges("EST5EDT,59/2,300/2", {{.at = "2024-02-29T07:00:00Z",
                                       .before = -18000,
                                       .after = -14400,
                                       .afterIsDst = true},
                                      {.at = "2024-10-27T06:00:00Z",
                                       .before = -14400,
                                       .after = -18000,
                                       .afterIsDst = false}});
  checkChanges("EST5EDT,J60/2,J300/2", {{.at = "2024-03-01T07:00:00Z",
                                         .before = -18000,
                                         .after = -14400,
                                         .afterIsDst = true},
                                        {.at = "2024-10-27T06:00:00Z",
                                         .before = -14400,
                                         .after = -18000,
                                         .afterIsDst = false}});
  checkChanges("EST5EDT,J59/2,J300/2", {{.at = "2024-02-28T07:00:00Z",
                                         .before = -18000,
                                         .after = -14400,
                                         .afterIsDst = true},
                                        {.at = "2024-10-27T06:00:00Z",
                                         .before = -14400,
                                         .after = -18000,
                                         .afterIsDst = false}});
}

TEST_CASE("a one-based day number follows the Gregorian century leap rule")
{
  checkChanges("EST5EDT,J60/2,J300/2", {{.at = "2000-03-01T07:00:00Z",
                                         .before = -18000,
                                         .after = -14400,
                                         .afterIsDst = true},
                                        {.at = "2000-10-27T06:00:00Z",
                                         .before = -14400,
                                         .after = -18000,
                                         .afterIsDst = false},
                                        {.at = "2100-03-01T07:00:00Z",
                                         .before = -18000,
                                         .after = -14400,
                                         .afterIsDst = true},
                                        {.at = "2100-10-27T06:00:00Z",
                                         .before = -14400,
                                         .after = -18000,
                                         .afterIsDst = false}});
}

TEST_CASE("a transition time may be negative or reach 167 hours")
{
  checkChanges("<-03>3<-02>,M3.5.0/-2,M10.5.0/-1",
               {{.at = "2024-03-31T01:00:00Z",
                 .before = -10800,
                 .after = -7200,
                 .afterIsDst = true},
                {.at = "2024-10-27T01:00:00Z",
                 .before = -7200,
                 .after = -10800,
                 .afterIsDst = false}});
  checkChanges("EST5EDT,M3.2.0/167,M11.1.0", {{.at = "2024-03-17T04:00:00Z",
                                               .before = -18000,
                                               .after = -14400,
                                               .afterIsDst = true}});
}

TEST_CASE("America/New_York changes in year 1 and in year 9999")
{
  checkChanges("EST5EDT,M3.2.0,M11.1.0", {{.at = "0001-03-11T07:00:00Z",
                                           .before = -18000,
                                           .after = -14400,
                                           .afterIsDst = true},
                                          {.at = "0001-11-04T06:00:00Z",
                                           .before = -14400,
                                           .after = -18000,
                                           .afterIsDst = false},
                                          {.at = "9999-03-14T07:00:00Z",
                                           .before = -18000,
                                           .after = -14400,
                                           .afterIsDst = true},
                                          {.at = "9999-11-07T06:00:00Z",
                                           .before = -14400,
                                           .after = -18000,
                                           .afterIsDst = false}});
}

TEST_CASE("offsetAt repeats every 400 years of the Gregorian calendar")
{
  for (const auto* text :
       {"EST5EDT,M3.2.0,M11.1.0", "<-04>4<-03>,M9.1.6/24,M4.1.6/24",
        "XXX3EDT4,0/0,J365/23"}) {
    const auto rule = ruleOf(text);
    for (const auto instant :
         {FIRST_SECOND_OF_1900, std::int64_t{0}, std::int64_t{1720000000},
          secondsOf("2024-06-01T12:00:00Z")}) {
      CHECK(sameOffset(offsetAt(rule, instant),
                       offsetAt(rule, instant + GREGORIAN_CYCLE_SECONDS)));
      CHECK(sameOffset(offsetAt(rule, instant),
                       offsetAt(rule, instant - 3 * GREGORIAN_CYCLE_SECONDS)));
    }
  }
}

TEST_CASE("offsetAt and nextTransition accept every 64-bit instant")
{
  const auto rule = ruleOf("EST5EDT,M3.2.0,M11.1.0");
  const auto lowest = offsetAt(rule, std::numeric_limits<std::int64_t>::min());
  const auto highest = offsetAt(rule, std::numeric_limits<std::int64_t>::max());
  CHECK(
      (lowest.utcOffsetSeconds == -18000 || lowest.utcOffsetSeconds == -14400));
  CHECK((highest.utcOffsetSeconds == -18000 ||
         highest.utcOffsetSeconds == -14400));
  CHECK(!nextTransition(rule, std::numeric_limits<std::int64_t>::max())
             .has_value());
  const auto afterLowest =
      nextTransition(rule, std::numeric_limits<std::int64_t>::min());
  CHECK(afterLowest.has_value());
  if (afterLowest) {
    CHECK(*afterLowest > std::numeric_limits<std::int64_t>::min());
  }
}

TEST_CASE("nextTransition walks every change from 1900 to 2100 in order")
{
  const auto rule = ruleOf("EST5EDT,M3.2.0,M11.1.0");
  auto current = FIRST_SECOND_OF_1900;
  auto count = 0;
  while (const auto next = nextTransition(rule, current)) {
    if (*next >= FIRST_SECOND_OF_2100) {
      break;
    }
    CHECK(*next > current);
    CHECK(sameOffset(offsetAt(rule, *next - 1), offsetAt(rule, current)));
    CHECK(offsetAt(rule, *next).utcOffsetSeconds !=
          offsetAt(rule, current).utcOffsetSeconds);
    current = *next;
    ++count;
  }
  CHECK(count == 400);
}

TEST_CASE(
    "a start on January 1 local time takes effect before the UTC new year")
{
  const auto rule = ruleOf("<+14>-14<+15>,0/0,J180");

  const auto before = offsetAt(rule, secondsOf("2025-12-31T09:59:59Z"));
  const auto after = offsetAt(rule, secondsOf("2025-12-31T10:00:00Z"));

  CHECK(before.utcOffsetSeconds == 14 * 3600);
  CHECK_FALSE(before.isDst);
  CHECK(after.utcOffsetSeconds == 15 * 3600);
  CHECK(after.isDst);
  CHECK(nextTransition(rule, secondsOf("2025-12-31T09:00:00Z")) ==
        secondsOf("2025-12-31T10:00:00Z"));
}

TEST_CASE("an end on December 31 local time after the UTC new year keeps "
          "daylight time until it")
{
  const auto rule = ruleOf("<-11>11<-10>,J60,364/23");

  const auto lastDaylight = offsetAt(rule, secondsOf("2027-01-01T08:59:59Z"));
  const auto firstStandard = offsetAt(rule, secondsOf("2027-01-01T09:00:00Z"));

  CHECK(lastDaylight.utcOffsetSeconds == -10 * 3600);
  CHECK(lastDaylight.isDst);
  CHECK(firstStandard.utcOffsetSeconds == -11 * 3600);
  CHECK_FALSE(firstStandard.isDst);
}

TEST_CASE("transition dates in January and December are accepted")
{
  checkChanges("EST5EDT,M1.1.0,M11.1.0", {{.at = "2024-01-07T07:00:00Z",
                                           .before = NEW_YORK_STANDARD,
                                           .after = NEW_YORK_DAYLIGHT,
                                           .afterIsDst = true}});
  checkChanges("EST5EDT,M3.2.0,M12.1.0", {{.at = "2024-12-01T06:00:00Z",
                                           .before = NEW_YORK_DAYLIGHT,
                                           .after = NEW_YORK_STANDARD,
                                           .afterIsDst = false}});
}

TEST_CASE("Julian day 1 is the first day of the year in a transition")
{
  checkChanges("EST5EDT,J1/2,J300/2", {{.at = "2024-01-01T07:00:00Z",
                                        .before = NEW_YORK_STANDARD,
                                        .after = NEW_YORK_DAYLIGHT,
                                        .afterIsDst = true}});
}

TEST_CASE("offsets with zero minutes or zero seconds are accepted")
{
  CHECK(ruleOf("EST5:00").standardUtcOffsetSeconds == NEW_YORK_STANDARD);
  CHECK(ruleOf("EST5:30:00").standardUtcOffsetSeconds == -19800);
}

TEST_CASE("unquoted names accept lowercase a and z and reject a backtick or "
          "an at sign")
{
  CHECK(ruleOf("abc5").standardUtcOffsetSeconds == NEW_YORK_STANDARD);
  CHECK(ruleOf("zaz5").standardUtcOffsetSeconds == NEW_YORK_STANDARD);
  checkRejected("ABC`5");
  checkRejected("ABC@5");
}

TEST_CASE("parsePosixTz requires a daylight name and a comma before the rule")
{
  checkRejected("EST5,M3.2.0,M11.1.0");
  checkRejected("EST5EDT4M3.2.0,M11.1.0");
}

TEST_CASE("nextTransition finds a change that falls in early January from the "
          "last days of the year before")
{
  checkChanges("EST5EDT,J365/23,M3.2.0", {{.at = "2025-01-01T04:00:00Z",
                                           .before = NEW_YORK_STANDARD,
                                           .after = NEW_YORK_DAYLIGHT,
                                           .afterIsDst = true}});
}

TEST_CASE("nextTransition returns a change at the largest 64-bit instant")
{
  const auto rule = ruleOf("EST5EDT,338/10:30:07,M11.1.0");
  const auto largest = std::numeric_limits<std::int64_t>::max();
  CHECK(sameOffset(offsetAt(rule, largest - 3600),
                   ZoneOffset{NEW_YORK_STANDARD, false}));
  CHECK(
      sameOffset(offsetAt(rule, largest), ZoneOffset{NEW_YORK_DAYLIGHT, true}));
  CHECK(nextTransition(rule, largest - 3600) == largest);
}

TEST_CASE("a quoted name must be closed and hold only the allowed characters")
{
  CHECK(ruleOf("<+5-6>5").standardUtcOffsetSeconds == NEW_YORK_STANDARD);
  checkRejected("<5");
  checkRejected("<5<EST>5");
}

TEST_CASE("a transition of the year before still decides the state at the "
          "first instant of a year")
{
  const auto rule = ruleOf("AAA0BBB,J365/25,J365/27");
  const auto at = secondsOf("2100-01-01T00:00:00Z");
  CHECK(sameOffset(offsetAt(rule, at), ZoneOffset{0, false}));
  CHECK(nextTransition(rule, at) == secondsOf("2100-01-01T01:00:00Z"));
}

TEST_CASE("a transition of the year after still decides the state at the last "
          "instant of a year")
{
  const auto rule = ruleOf("AAA0BBB,J1/-1,J300/2");
  const auto at = secondsOf("2099-12-31T23:30:00Z");
  CHECK(sameOffset(offsetAt(rule, at), ZoneOffset{3600, true}));
  CHECK(nextTransition(rule, at) == secondsOf("2100-10-27T01:00:00Z"));
}
