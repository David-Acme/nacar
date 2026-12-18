#include "allocation-counter.hxx"
#include "paragraphAllocFiles.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/paragraph/paragraph-allocator.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <thread>

namespace
{
constexpr double SIZE_PX = 16.0;
constexpr double NARROW_PX = 240.0;
constexpr double WIDE_PX = 480.0;
constexpr double FIVE_LINE_PX = 300.0;
constexpr double FORTY_LINE_PX = 170.0;
constexpr auto RELAYOUTS = std::size_t{200};
constexpr std::string_view PARAGRAPH =
    "The quick brown fox jumps over the lazy dog. Pack my box with five "
    "dozen liquor jugs; supercalifragilisticexpialidocious, wrapping the "
    "wine-glass with care.";
constexpr std::string_view ONE_LINE = "Short line.";
constexpr std::string_view MIXED_BIDI =
    "The word \u05E9\u05DC\u05D5\u05DD means peace; \u0645\u0631\u062D"
    "\u0628\u0627 means hello; numbers 123 and 456 stay ltr, \u05D0\u05D1"
    "\u05D2 again, then latin text wraps onto more lines.";

struct RelayoutCost
{
  std::size_t failures = 0;
  std::size_t systemAllocations = 0;
  std::size_t heapAllocations = 0;
};

std::span<const std::byte> fontBytes()
{
  for (const auto& file : nacar::test::paragraphAllocFiles()) {
    if (file.name == "nacar-test-bidi.ttf") {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}

struct LayoutTextSpec
{
  nacar::text::FontFace& face;
  std::string_view text;
  double widthPx = 0.0;
  nacar::text::ParagraphLayout& layout;
};

bool layoutText(LayoutTextSpec spec)
{
  const auto [face, text, widthPx, layout] = spec;
  const auto params = nacar::text::ParagraphParams{
      .face = face,
      .sizePx = SIZE_PX,
      .text = text,
      .widthPx = widthPx,
      .direction = nacar::text::ParagraphDirection::automatic,
      .alignment = nacar::text::ParagraphAlignment::start};
  return nacar::text::layoutParagraph(params, layout).has_value();
}

struct LayoutAtSpec
{
  nacar::text::FontFace& face;
  double widthPx = 0.0;
  nacar::text::ParagraphLayout& layout;
};

bool layoutAt(LayoutAtSpec spec)
{
  const auto [face, widthPx, layout] = spec;
  return layoutText(LayoutTextSpec{.face = face,
                                   .text = PARAGRAPH,
                                   .widthPx = widthPx,
                                   .layout = layout});
}

struct RelayoutCostSpec
{
  nacar::text::FontFace& face;
  std::string_view text;
  std::span<const double> widths;
  nacar::text::ParagraphLayout& layout;
};

RelayoutCost relayoutCost(RelayoutCostSpec spec)
{
  const auto [face, text, widths, layout] = spec;
  auto cost = RelayoutCost{};
  const auto pool = nacar::text::detail::poolStats();
  const auto heap = nacar::test::allocationCount();
  for (auto step = std::size_t{0}; step < RELAYOUTS; ++step) {
    const auto width = widths[step % widths.size()];
    cost.failures += layoutText(LayoutTextSpec{.face = face,
                                               .text = text,
                                               .widthPx = width,
                                               .layout = layout})
                         ? std::size_t{0}
                         : std::size_t{1};
  }
  cost.systemAllocations = nacar::text::detail::poolStats().systemAllocations -
                           pool.systemAllocations;
  cost.heapAllocations = nacar::test::allocationCount() - heap;
  return cost;
}

struct RelayoutAfterWarmUpSpec
{
  nacar::text::FontFace& face;
  std::string_view text;
  std::span<const double> widths;
  nacar::text::ParagraphLayout& layout;
};

RelayoutCost relayoutAfterWarmUp(RelayoutAfterWarmUpSpec spec)
{
  const auto [face, text, widths, layout] = spec;
  static_cast<void>(relayoutCost(RelayoutCostSpec{.face = face,
                                                  .text = text,
                                                  .widths = widths,
                                                  .layout = layout}));
  return relayoutCost(RelayoutCostSpec{.face = face,
                                       .text = text,
                                       .widths = widths,
                                       .layout = layout});
}

std::string cyclicText(std::size_t length)
{
  auto text = std::string{};
  text.reserve(length);
  while (text.size() < length) {
    text +=
        PARAGRAPH.substr(0, std::min(PARAGRAPH.size(), length - text.size()));
  }
  return text;
}

constexpr std::size_t POOL_LIMIT_BYTES = std::size_t{64} * 1024;
constexpr std::size_t RESOLVE_FIXED_BYTES = 28;
constexpr std::size_t RESOLVE_BYTES_PER_CHAR = 6;
constexpr std::size_t POOL_LIMIT_CHARS =
    (POOL_LIMIT_BYTES - RESOLVE_FIXED_BYTES) / RESOLVE_BYTES_PER_CHAR;

struct RelayoutAllocations
{
  std::size_t pooled = 0;
  std::size_t large = 0;
  std::size_t heap = 0;
};

struct RelayoutAllocationsAtSpec
{
  nacar::text::FontFace& face;
  std::size_t length = 0;
  nacar::text::ParagraphLayout& layout;
};

RelayoutAllocations relayoutAllocationsAt(RelayoutAllocationsAtSpec spec)
{
  const auto [face, length, layout] = spec;
  const auto text = cyclicText(length);
  REQUIRE(layoutText(LayoutTextSpec{.face = face,
                                    .text = text,
                                    .widthPx = NARROW_PX,
                                    .layout = layout}));
  const auto before = nacar::text::detail::poolStats();
  const auto heapBefore = nacar::test::allocationCount();
  const auto ok = layoutText(LayoutTextSpec{.face = face,
                                            .text = text,
                                            .widthPx = NARROW_PX,
                                            .layout = layout});
  const auto after = nacar::text::detail::poolStats();
  const auto heapAfter = nacar::test::allocationCount();
  REQUIRE(ok);
  const auto system = after.systemAllocations - before.systemAllocations;
  const auto large = after.largeAllocations - before.largeAllocations;
  return RelayoutAllocations{.pooled = system - large,
                             .large = large,
                             .heap = heapAfter - heapBefore};
}

bool anyAllocation(const RelayoutAllocations& allocations)
{
  return allocations.pooled != 0 || allocations.large != 0 ||
         allocations.heap != 0;
}
}

TEST_CASE("the first layout of a fresh paragraph allocates, as a control")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  const auto before = nacar::test::allocationCount();
  const auto ok = layoutAt(LayoutAtSpec{.face = face.value(),
                                        .widthPx = NARROW_PX,
                                        .layout = layout});
  CHECK(ok);
  CHECK(nacar::test::allocationCount() > before);
}

TEST_CASE("relayout at another width allocates no C++ heap memory")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  REQUIRE(layoutAt(LayoutAtSpec{.face = face.value(),
                                .widthPx = NARROW_PX,
                                .layout = layout}));
  REQUIRE(layoutAt(LayoutAtSpec{.face = face.value(),
                                .widthPx = WIDE_PX,
                                .layout = layout}));

  auto failures = std::size_t{0};
  const auto before = nacar::test::allocationCount();
  for (auto step = std::size_t{0}; step < RELAYOUTS; ++step) {
    const auto width = step % 2 == 0 ? WIDE_PX : NARROW_PX;
    failures += layoutAt(LayoutAtSpec{.face = face.value(),
                                      .widthPx = width,
                                      .layout = layout})
                    ? std::size_t{0}
                    : std::size_t{1};
  }
  const auto allocated = nacar::test::allocationCount() - before;

  CHECK(failures == 0);
  CHECK(allocated == 0);
}

TEST_CASE("relayout after a failed layout allocates no system memory")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  REQUIRE(layoutAt(LayoutAtSpec{.face = face.value(),
                                .widthPx = NARROW_PX,
                                .layout = layout}));
  const auto text = std::string(8000, 'W');
  const auto failing = nacar::text::ParagraphParams{
      .face = face.value(),
      .sizePx = 4096.0,
      .text = text,
      .widthPx = 0.0,
      .direction = nacar::text::ParagraphDirection::automatic,
      .alignment = nacar::text::ParagraphAlignment::start};
  REQUIRE_FALSE(nacar::text::layoutParagraph(failing, layout).has_value());

  const auto before = nacar::test::allocationCount();
  const auto pooled = nacar::text::detail::poolStats().systemAllocations;
  const auto ok = layoutAt(LayoutAtSpec{.face = face.value(),
                                        .widthPx = NARROW_PX,
                                        .layout = layout});
  const auto heapAfter = nacar::test::allocationCount();
  const auto pooledAfter = nacar::text::detail::poolStats().systemAllocations;
  CHECK(ok);
  CHECK(heapAfter == before);
  CHECK(pooledAfter == pooled);
}

TEST_CASE(
    "relayout of a one-line paragraph makes no system allocation after warm-up")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  const auto widths = std::array{WIDE_PX, NARROW_PX};
  REQUIRE(layoutText(LayoutTextSpec{.face = face.value(),
                                    .text = ONE_LINE,
                                    .widthPx = WIDE_PX,
                                    .layout = layout}));
  CHECK(layout.lines().size() == 1);

  const auto cost =
      relayoutAfterWarmUp(RelayoutAfterWarmUpSpec{.face = face.value(),
                                                  .text = ONE_LINE,
                                                  .widths = widths,
                                                  .layout = layout});
  CHECK(cost.failures == 0);
  CHECK(cost.systemAllocations == 0);
  CHECK(cost.heapAllocations == 0);
}

TEST_CASE("relayout of a five-line paragraph makes no system allocation after "
          "warm-up")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  const auto widths = std::array{FIVE_LINE_PX};
  REQUIRE(layoutText(LayoutTextSpec{.face = face.value(),
                                    .text = PARAGRAPH,
                                    .widthPx = FIVE_LINE_PX,
                                    .layout = layout}));
  CHECK(layout.lines().size() == 5);

  const auto cost =
      relayoutAfterWarmUp(RelayoutAfterWarmUpSpec{.face = face.value(),
                                                  .text = PARAGRAPH,
                                                  .widths = widths,
                                                  .layout = layout});
  CHECK(cost.failures == 0);
  CHECK(cost.systemAllocations == 0);
  CHECK(cost.heapAllocations == 0);
}

TEST_CASE("relayout of a forty-line paragraph makes no system allocation after "
          "warm-up")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  auto forty = std::string{};
  for (auto copy = std::size_t{0}; copy < 5; ++copy) {
    forty += PARAGRAPH;
    forty += ' ';
  }
  const auto widths = std::array{FORTY_LINE_PX};
  REQUIRE(layoutText(LayoutTextSpec{.face = face.value(),
                                    .text = forty,
                                    .widthPx = FORTY_LINE_PX,
                                    .layout = layout}));
  CHECK(layout.lines().size() == 40);

  const auto cost =
      relayoutAfterWarmUp(RelayoutAfterWarmUpSpec{.face = face.value(),
                                                  .text = forty,
                                                  .widths = widths,
                                                  .layout = layout});
  CHECK(cost.failures == 0);
  CHECK(cost.systemAllocations == 0);
  CHECK(cost.heapAllocations == 0);
}

TEST_CASE("relayout of a mixed bidi paragraph makes no system allocation after "
          "warm-up")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  const auto widths = std::array{NARROW_PX, WIDE_PX};
  REQUIRE(layoutText(LayoutTextSpec{.face = face.value(),
                                    .text = MIXED_BIDI,
                                    .widthPx = NARROW_PX,
                                    .layout = layout}));

  const auto cost =
      relayoutAfterWarmUp(RelayoutAfterWarmUpSpec{.face = face.value(),
                                                  .text = MIXED_BIDI,
                                                  .widths = widths,
                                                  .layout = layout});
  CHECK(cost.failures == 0);
  CHECK(cost.systemAllocations == 0);
  CHECK(cost.heapAllocations == 0);
}

TEST_CASE(
    "relayout across many widths makes no system allocation after warm-up")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  const auto widths = std::array{200.0, 240.0, 320.0, 400.0, 480.0, 560.0};
  REQUIRE(layoutAt(LayoutAtSpec{.face = face.value(),
                                .widthPx = WIDE_PX,
                                .layout = layout}));

  const auto cost =
      relayoutAfterWarmUp(RelayoutAfterWarmUpSpec{.face = face.value(),
                                                  .text = PARAGRAPH,
                                                  .widths = widths,
                                                  .layout = layout});
  CHECK(cost.failures == 0);
  CHECK(cost.systemAllocations == 0);
  CHECK(cost.heapAllocations == 0);
}

TEST_CASE("a cold thread's first layout makes system allocations, as a control")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto allocated = std::size_t{0};
  auto ok = false;
  std::thread([&face, &allocated, &ok] {
    auto layout = nacar::text::ParagraphLayout{};
    const auto start = nacar::text::detail::poolStats();
    ok = layoutAt(LayoutAtSpec{.face = face.value(),
                               .widthPx = NARROW_PX,
                               .layout = layout});
    allocated = nacar::text::detail::poolStats().systemAllocations -
                start.systemAllocations;
  }).join();
  CHECK(ok);
  CHECK(allocated > 0);
}

TEST_CASE("the pool limit is the only boundary: below it a relayout allocates "
          "nothing, above it only large blocks")
{
  auto face =
      nacar::text::FontFace::load(fontBytes(), nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  auto below = std::size_t{1};
  auto above = std::size_t{20000};
  REQUIRE_FALSE(anyAllocation(
      relayoutAllocationsAt(RelayoutAllocationsAtSpec{.face = face.value(),
                                                      .length = below,
                                                      .layout = layout})));
  REQUIRE(anyAllocation(
      relayoutAllocationsAt(RelayoutAllocationsAtSpec{.face = face.value(),
                                                      .length = above,
                                                      .layout = layout})));
  while (above - below > 1) {
    const auto middle = below + (above - below) / 2;
    if (anyAllocation(relayoutAllocationsAt(
            RelayoutAllocationsAtSpec{.face = face.value(),
                                      .length = middle,
                                      .layout = layout}))) {
      above = middle;
    }
    else {
      below = middle;
    }
  }
  CAPTURE(below, above, POOL_LIMIT_CHARS);
  const auto atBelow =
      relayoutAllocationsAt(RelayoutAllocationsAtSpec{.face = face.value(),
                                                      .length = below,
                                                      .layout = layout});
  const auto atAbove =
      relayoutAllocationsAt(RelayoutAllocationsAtSpec{.face = face.value(),
                                                      .length = above,
                                                      .layout = layout});
  CHECK(atBelow.pooled == 0);
  CHECK(atBelow.large == 0);
  CHECK(atBelow.heap == 0);
  CHECK(atAbove.pooled == 0);
  CHECK(atAbove.large >= 1);
  CHECK(below == POOL_LIMIT_CHARS);
}

TEST_CASE("destroying every layout and face leaves only the blocks cached on "
          "this thread outstanding")
{
  {
    auto face = nacar::text::FontFace::load(fontBytes(),
                                            nacar::text::fonts::FontFile{});
    REQUIRE(face.has_value());
    auto wide = nacar::text::ParagraphLayout{};
    auto narrow = nacar::text::ParagraphLayout{};
    REQUIRE(layoutAt(LayoutAtSpec{.face = face.value(),
                                  .widthPx = WIDE_PX,
                                  .layout = wide}));
    REQUIRE(layoutAt(LayoutAtSpec{.face = face.value(),
                                  .widthPx = NARROW_PX,
                                  .layout = narrow}));
    REQUIRE(layoutText(LayoutTextSpec{.face = face.value(),
                                      .text = MIXED_BIDI,
                                      .widthPx = NARROW_PX,
                                      .layout = narrow}));
    const auto text = std::string(8000, 'W');
    const auto failing = nacar::text::ParagraphParams{
        .face = face.value(),
        .sizePx = 4096.0,
        .text = text,
        .widthPx = 0.0,
        .direction = nacar::text::ParagraphDirection::automatic,
        .alignment = nacar::text::ParagraphAlignment::start};
    REQUIRE_FALSE(nacar::text::layoutParagraph(failing, wide).has_value());
  }
  const auto pool = nacar::text::detail::poolStats();
  const auto cached = nacar::text::detail::cacheStats();
  CHECK(pool.systemAllocations - pool.systemDeallocations == cached.blocks);
  CHECK(cached.blocks > 0);
}
