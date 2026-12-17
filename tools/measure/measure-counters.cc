#include "measure/measure-counters.hxx"

#include "measure/measure-errors.hxx"

#include <charconv>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace nacar::measure
{
namespace
{
constexpr auto VOLUNTARY_KEY = std::string_view{"voluntary_ctxt_switches:"};
constexpr auto NONVOLUNTARY_KEY =
    std::string_view{"nonvoluntary_ctxt_switches:"};
constexpr auto LINE_END = '\n';
constexpr auto DECIMAL_BASE = 10;

std::optional<std::uint64_t> fieldValue(std::string_view status,
                                        std::string_view key)
{
  while (!status.empty()) {
    const auto end = status.find(LINE_END);
    const auto line = status.substr(0, end);
    if (line.starts_with(key)) {
      auto digits = line.substr(key.size());
      while (!digits.empty() &&
             (digits.front() == ' ' || digits.front() == '\t')) {
        digits.remove_prefix(1);
      }
      auto value = std::uint64_t{0};
      const auto* last = digits.data() + digits.size();
      const auto parsed =
          std::from_chars(digits.data(), last, value, DECIMAL_BASE);
      if (digits.empty() || parsed.ec != std::errc{} || parsed.ptr != last) {
        return std::nullopt;
      }
      return value;
    }
    if (end == std::string_view::npos) {
      break;
    }
    status.remove_prefix(end + 1U);
  }
  return std::nullopt;
}
}

Result<std::uint64_t> parseSwitchCount(std::string_view status)
{
  const auto voluntary = fieldValue(status, VOLUNTARY_KEY);
  const auto nonvoluntary = fieldValue(status, NONVOLUNTARY_KEY);
  if (!voluntary || !nonvoluntary) {
    return fail(measure_errors::COUNTER_FAILED,
                "voluntary_ctxt_switches or nonvoluntary_ctxt_switches is "
                "missing or not a number");
  }
  return *voluntary + *nonvoluntary;
}

Result<std::uint64_t> wakeupDelta(const WakeupSample& before,
                                  const WakeupSample& after)
{
  auto total = std::uint64_t{0};
  for (const auto& [id, count] : after) {
    const auto earlier = before.find(id);
    const auto base =
        earlier == before.end() ? std::uint64_t{0} : earlier->second;
    if (count < base) {
      return fail(measure_errors::COUNTER_DECREASED,
                  "counter " + std::to_string(id) + " went from " +
                      std::to_string(base) + " to " + std::to_string(count));
    }
    total += count - base;
  }
  return total;
}
}
