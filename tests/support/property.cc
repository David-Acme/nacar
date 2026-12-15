#include "property.hxx"

#include <catch2/catch_test_macros.hpp>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace nacar::test_support
{
namespace
{
std::optional<std::string> environmentText(const char* name)
{
  const auto* const value = std::getenv(name);
  if (value == nullptr) {
    return std::nullopt;
  }
  return std::string{value};
}

template <typename Number>
std::optional<Number> parseNumber(const std::string& text)
{
  auto value = Number{};
  const auto* const end = text.data() + text.size();
  const auto [last, error] = std::from_chars(text.data(), end, value);
  if (text.empty() || error != std::errc{} || last != end) {
    return std::nullopt;
  }
  return value;
}
}

PropertyRun propertyRun(std::string_view name, std::uint64_t defaultSeed)
{
  auto run = PropertyRun{.name = name,
                         .seed = defaultSeed,
                         .cases = DEFAULT_PROPERTY_CASES};

  if (const auto text = environmentText("NACAR_PROPERTY_SEED")) {
    const auto seed = parseNumber<std::uint64_t>(*text);
    if (seed) {
      run.seed = *seed;
    }
    else {
      FAIL_CHECK(
          "NACAR_PROPERTY_SEED must be an unsigned decimal integer, got '" +
          *text + "'");
    }
  }
  if (const auto text = environmentText("NACAR_PROPERTY_CASES")) {
    const auto cases = parseNumber<std::size_t>(*text);
    if (cases && *cases > 0) {
      run.cases = *cases;
    }
    else {
      FAIL_CHECK(
          "NACAR_PROPERTY_CASES must be a positive decimal integer, got '" +
          *text + "'");
    }
  }
  return run;
}

void reportFailure(const PropertyFailure& failure)
{
  const auto failingCase = failure.caseIndex + 1;
  const auto message =
      "property \"" + std::string{failure.run.name} + "\" failed at case " +
      std::to_string(failingCase) + " of " + std::to_string(failure.run.cases) +
      " with seed " + std::to_string(failure.run.seed) +
      " (replay with NACAR_PROPERTY_SEED=" + std::to_string(failure.run.seed) +
      " NACAR_PROPERTY_CASES=" + std::to_string(failingCase) +
      "): " + failure.detail;
  FAIL_CHECK(message);
}

void reportPass(const PropertyRun& run)
{
  SUCCEED("property \"" + std::string{run.name} + "\" held for " +
          std::to_string(run.cases) + " cases with seed " +
          std::to_string(run.seed));
}
}
