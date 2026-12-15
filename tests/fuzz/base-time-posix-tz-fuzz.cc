#include "base/time/posix-tz.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/time/time-errors.hxx>
#include <string>
#include <string_view>

namespace
{
constexpr std::int64_t GREGORIAN_CYCLE_SECONDS = 146097LL * 86400;
constexpr std::int64_t PERIOD_CHECK_LIMIT = 1125899906842624;
constexpr std::size_t INSTANT_BYTES = 8;

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

bool sameOffset(nacar::tz_detail::ZoneOffset left,
                nacar::tz_detail::ZoneOffset right)
{
  return left.utcOffsetSeconds == right.utcOffsetSeconds &&
         left.isDst == right.isDst;
}

std::int64_t instantFrom(const std::uint8_t* data, std::size_t size)
{
  auto value = std::uint64_t{0};
  for (auto index = std::size_t{0}; index < size && index < INSTANT_BYTES;
       ++index) {
    value = (value << 8U) | data[size - 1 - index];
  }
  return static_cast<std::int64_t>(value);
}

void checkPeriod(const nacar::tz_detail::PosixTzRule& rule,
                 std::int64_t instant)
{
  if (instant <= -PERIOD_CHECK_LIMIT || instant >= PERIOD_CHECK_LIMIT) {
    return;
  }
  require(sameOffset(nacar::tz_detail::offsetAt(rule, instant),
                     nacar::tz_detail::offsetAt(rule,
                                                instant +
                                                    GREGORIAN_CYCLE_SECONDS)));
}

void checkNextTransition(const nacar::tz_detail::PosixTzRule& rule,
                         std::int64_t instant)
{
  const auto next = nacar::tz_detail::nextTransition(rule, instant);
  if (!next) {
    return;
  }
  require(*next > instant);
  const auto before = nacar::tz_detail::offsetAt(rule, instant);
  require(sameOffset(nacar::tz_detail::offsetAt(rule, *next - 1), before));
  require(nacar::tz_detail::offsetAt(rule, *next).utcOffsetSeconds !=
          before.utcOffsetSeconds);
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::string(data, data + size);
  const auto text = std::string_view{bytes};
  const auto rule = nacar::tz_detail::parsePosixTz(text);
  if (!rule) {
    require(nacar::is(rule.error(), nacar::time_errors::INVALID_TZ_RULE));
    return 0;
  }
  const auto instant = instantFrom(data, size);
  checkPeriod(*rule, instant);
  checkNextTransition(*rule, instant);
  return 0;
}
