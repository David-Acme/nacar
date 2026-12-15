#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace nacar::test_support
{
inline constexpr std::size_t DEFAULT_PROPERTY_CASES = 1000;

struct PropertyRun
{
  std::string_view name;
  std::uint64_t seed = 0;
  std::size_t cases = 0;
};

struct PropertyFailure
{
  PropertyRun run;
  std::size_t caseIndex = 0;
  std::string detail;
};

PropertyRun propertyRun(std::string_view name, std::uint64_t defaultSeed);
void reportFailure(const PropertyFailure& failure);
void reportPass(const PropertyRun& run);

template <typename Generate, typename Check>
struct PropertySpec
{
  std::string_view name;
  std::uint64_t seed = 0;
  Generate generate;
  Check check;
};

template <typename Generate, typename Check>
void checkProperty(const PropertySpec<Generate, Check>& spec)
{
  const auto run = propertyRun(spec.name, spec.seed);
  auto random = nacar::test::SeededRandom{run.seed};
  for (auto caseIndex = std::size_t{0}; caseIndex < run.cases; ++caseIndex) {
    const auto input = spec.generate(std::ref(random));
    auto detail = spec.check(input);
    if (detail.has_value()) {
      reportFailure(PropertyFailure{.run = run,
                                    .caseIndex = caseIndex,
                                    .detail = std::move(*detail)});
      return;
    }
  }
  reportPass(run);
}
}
