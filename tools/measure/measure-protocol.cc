#include "measure/measure-protocol.hxx"

#include "measure/measure-errors.hxx"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <system_error>
#include <tl/expected.hpp>

namespace nacar::measure
{
namespace
{
constexpr auto FIRST_FRAME_PREFIX = std::string_view{"first-frame "};
constexpr auto FRAMES_PREFIX = std::string_view{"frames "};
constexpr auto MAX_DIGITS = std::size_t{20};
constexpr auto DECIMAL_BASE = 10;

Result<std::uint64_t> parseCount(std::string_view line, std::string_view digits)
{
  if (digits.empty() || digits.size() > MAX_DIGITS) {
    return fail(measure_errors::RECORD_MALFORMED, std::string{line});
  }
  if (digits.size() > 1U && digits.front() == '0') {
    return fail(measure_errors::RECORD_MALFORMED, std::string{line});
  }
  for (const auto character : digits) {
    if (character < '0' || character > '9') {
      return fail(measure_errors::RECORD_MALFORMED, std::string{line});
    }
  }
  auto value = std::uint64_t{0};
  const auto* last = digits.data() + digits.size();
  const auto parsed = std::from_chars(digits.data(), last, value, DECIMAL_BASE);
  if (parsed.ec != std::errc{} || parsed.ptr != last) {
    return fail(measure_errors::RECORD_MALFORMED, std::string{line});
  }
  return value;
}
}

Result<ReportRecord> parseReportRecord(std::string_view line)
{
  if (line.starts_with(FIRST_FRAME_PREFIX)) {
    const auto count = parseCount(line, line.substr(FIRST_FRAME_PREFIX.size()));
    if (!count) {
      return tl::unexpected<Error>{count.error()};
    }
    if (*count == 0) {
      return fail(measure_errors::RECORD_MALFORMED, std::string{line});
    }
    return ReportRecord{.kind = RecordKind::firstFrame, .count = *count};
  }
  if (line.starts_with(FRAMES_PREFIX)) {
    const auto count = parseCount(line, line.substr(FRAMES_PREFIX.size()));
    if (!count) {
      return tl::unexpected<Error>{count.error()};
    }
    return ReportRecord{.kind = RecordKind::frames, .count = *count};
  }
  return fail(measure_errors::RECORD_MALFORMED, std::string{line});
}
}
