#include "allocation-counter.hxx"
#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-discovery.hxx"
#include "text/fonts/font-query.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace
{
constexpr auto HIT_ROUNDS = std::size_t{1000};

std::size_t allocationsSince(std::size_t before)
{
  return nacar::test::allocationCount() - before;
}
}

TEST_CASE(
    "the allocation counter sees a heap allocation it did not make itself")
{
  const auto before = nacar::test::allocationCount();

  const auto block = std::vector<std::uint64_t>(16, 1U);
  const std::uint64_t* volatile sink = block.data();

  CHECK(allocationsSince(before) >= 1);
  CHECK(block.size() == 16);
  CHECK(sink == block.data());
}

TEST_CASE(
    "a repeated system UI font query allocates nothing after the first query")
{
  auto fonts = nacar::text::fonts::FontDiscovery{
      nacar::text::fonts::openPlatformBackend()};
  auto file = nacar::text::fonts::FontFile{};
  const auto query = nacar::text::fonts::FontQuery{};
  if (!fonts.systemUiFont(query, file).has_value()) {
    SKIP("this platform has no system UI font through its backend");
  }

  const auto before = nacar::test::allocationCount();
  auto failures = std::size_t{0};
  for (auto round = std::size_t{0}; round < HIT_ROUNDS; ++round) {
    if (!fonts.systemUiFont(query, file).has_value()) {
      ++failures;
    }
  }
  const auto allocated = allocationsSince(before);

  CHECK(failures == 0);
  CHECK(allocated == 0);
}

TEST_CASE("a repeated fallback query allocates nothing after the first query")
{
  auto fonts = nacar::text::fonts::FontDiscovery{
      nacar::text::fonts::openPlatformBackend()};
  auto candidates = std::vector<nacar::text::fonts::FontFile>{};
  const auto points = std::vector<char32_t>{0x41};
  const auto query = nacar::text::fonts::FallbackQuery{.primaryFamily = {},
                                                       .locale = {},
                                                       .codePoints = points};
  if (!fonts.fallbackFonts(query, candidates).has_value()) {
    SKIP("this platform has no font for the fallback query");
  }

  const auto before = nacar::test::allocationCount();
  auto failures = std::size_t{0};
  for (auto round = std::size_t{0}; round < HIT_ROUNDS; ++round) {
    if (!fonts.fallbackFonts(query, candidates).has_value()) {
      ++failures;
    }
  }
  const auto allocated = allocationsSince(before);

  CHECK(failures == 0);
  CHECK(allocated == 0);
}

#ifdef NACAR_LINUX_LOOKUP_ALLOCATION_TEST
TEST_CASE("an uncached system UI lookup with a locale allocates a fixed number "
          "of times")
{
  auto fonts = nacar::text::fonts::FontDiscovery{
      nacar::text::fonts::openPlatformBackend()};
  auto file = nacar::text::fonts::FontFile{};
  if (!fonts.systemUiFont(nacar::text::fonts::FontQuery{}, file).has_value()) {
    SKIP("this platform has no system UI font through its backend");
  }

  auto query = nacar::text::fonts::FontQuery{};
  query.locale = "ja-JP";
  const auto before = nacar::test::allocationCount();
  const auto result = fonts.systemUiFont(query, file);
  const auto allocated = allocationsSince(before);

  CHECK(result.has_value());
  CHECK(allocated <= 4);
}
#endif
