#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <nacar/base/locale/locale.hxx>
#include <nacar/base/time/civil-time.hxx>
#include <nacar/test/fixed-zone.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace
{
constexpr auto ALLOWED_ERRORS = std::to_array<const nacar::ErrorDefinition*>({
    &nacar::locale_errors::INVALID_IDENTIFIER,
    &nacar::locale_errors::UNSUPPORTED_SKELETON,
    &nacar::locale_errors::INVALID_CALENDAR_VALUE,
    &nacar::locale_errors::INVALID_DIGITS,
    &nacar::locale_errors::INVALID_DECIMAL,
    &nacar::locale_errors::UNROUNDED_VALUE,
    &nacar::locale_errors::FORMAT_FAILED,
});

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

template <typename Value>
void checkOutcome(const nacar::Result<Value>& outcome)
{
  if (outcome.has_value()) {
    return;
  }
  require(std::ranges::any_of(ALLOWED_ERRORS,
                              [&outcome](const nacar::ErrorDefinition* rule) {
                                return outcome.error().definition == rule;
                              }));
}

const nacar::LocaleFormatter& systemFormatter()
{
  static const auto formatter = nacar::openSystemLocaleFormatter();
  static const auto fallback = nacar::openInvariantLocaleFormatter();
  return formatter ? *formatter : fallback;
}

struct Input
{
  const nacar::Locale& locale;
  std::string_view skeleton;
  const std::vector<std::string>& items;
  std::uint8_t selector;
  std::int64_t mantissa;
  std::int32_t scale;
};

void runAll(const nacar::LocaleFormatter& formatter, const Input& input)
{
  const auto date = std::chrono::year{2026} / 12 / 15;
  const auto zone = nacar::test::FixedZone{std::chrono::minutes{5 * 60 + 45}};
  const auto instant =
      nacar::Instant{std::chrono::sys_days{date}} + std::chrono::hours{20};
  const auto digits = static_cast<std::int32_t>(input.selector % 20) - 1;
  switch (input.selector % 4) {
    case 0:
      checkOutcome(formatter.formatDateTime(
          nacar::DateTimeRequest{.locale = input.locale,
                                 .date = date,
                                 .time = nacar::CivilTime{std::chrono::minutes{
                                     9 * 60 + 5}},
                                 .skeleton = input.skeleton}));
      break;
    case 1:
      checkOutcome(formatter.formatInstant(
          nacar::InstantRequest{.locale = input.locale,
                                .zone = zone,
                                .instant = instant,
                                .skeleton = input.skeleton}));
      break;
    case 2:
      checkOutcome(formatter.formatNumber(
          nacar::NumberRequest{.locale = input.locale,
                               .value = {.mantissa = input.mantissa,
                                         .scale = input.scale},
                               .minFractionDigits = digits,
                               .maxFractionDigits = digits + 1}));
      break;
    default:
      checkOutcome(formatter.formatList(
          nacar::ListRequest{.locale = input.locale,
                             .items = input.items,
                             .style = static_cast<nacar::ListStyle>(
                                 input.selector % 3)}));
      break;
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  if (size < 2) {
    return 0;
  }
  const auto text = std::string(data + 1, data + size);
  const auto split = text.find('\n');
  const auto tag = text.substr(0, split);
  const auto rest =
      split == std::string::npos ? std::string{} : text.substr(split + 1);
  const auto locale = nacar::parseLocale(tag);
  if (!locale) {
    checkOutcome(locale);
    return 0;
  }
  auto items = std::vector<std::string>{};
  auto current = std::string{};
  for (const auto value : rest) {
    if (value == ',') {
      items.push_back(current);
      current.clear();
    }
    else {
      current.push_back(value);
    }
  }
  items.push_back(current);
  const auto mantissa = static_cast<std::int64_t>(data[size - 1]) * 1000000007 -
                        static_cast<std::int64_t>(size) * 999983;
  const auto scale = static_cast<std::int32_t>(data[1] % 21) - 1;
  const auto input = Input{.locale = *locale,
                           .skeleton = rest,
                           .items = items,
                           .selector = data[0],
                           .mantissa = mantissa,
                           .scale = scale};
  runAll(nacar::openInvariantLocaleFormatter(), input);
  runAll(systemFormatter(), input);
  return 0;
}
