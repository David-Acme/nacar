#include "paragraph-test-data.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <thread>
#include <vector>

namespace
{
constexpr double SIZE_PX = 16.0;
constexpr auto RELAYOUTS = std::size_t{200};
constexpr std::array<double, 2> WIDTHS_PX{240.0, 480.0};
constexpr std::string_view TEXT =
    "The quick brown fox jumps over the lazy dog. \u05E9\u05DC\u05D5\u05DD "
    "means peace, and the next words wrap across several lines so that "
    "breaking, bidi runs and carets all change with the width of the box.";

using LineStarts = std::array<std::vector<std::uint32_t>, 2>;

struct LayoutAtSpec
{
  nacar::text::FontFace& face;
  double widthPx = 0.0;
  nacar::text::ParagraphLayout& layout;
};

bool layoutAt(LayoutAtSpec spec)
{
  const auto [face, widthPx, layout] = spec;
  const auto params = nacar::text::ParagraphParams{
      .face = face,
      .sizePx = SIZE_PX,
      .text = TEXT,
      .widthPx = widthPx,
      .direction = nacar::text::ParagraphDirection::automatic,
      .alignment = nacar::text::ParagraphAlignment::start};
  return nacar::text::layoutParagraph(params, layout).has_value();
}

std::vector<std::uint32_t> lineStartsAt(nacar::text::FontFace& face,
                                        double widthPx)
{
  auto layout = nacar::text::ParagraphLayout{};
  auto starts = std::vector<std::uint32_t>{};
  if (!layoutAt(
          LayoutAtSpec{.face = face, .widthPx = widthPx, .layout = layout})) {
    return starts;
  }
  for (const auto& line : layout.lines()) {
    starts.push_back(line.textBegin);
  }
  return starts;
}

std::size_t relayoutAll(const LineStarts& expected)
{
  auto face = nacar::text::FontFace::load(nacar::test::paragraphTestFontBytes(),
                                          nacar::text::fonts::FontFile{});
  if (!face.has_value()) {
    return RELAYOUTS;
  }
  auto layout = nacar::text::ParagraphLayout{};
  auto mismatches = std::size_t{0};
  for (auto step = std::size_t{0}; step < RELAYOUTS; ++step) {
    const auto index = step % WIDTHS_PX.size();
    if (!layoutAt(LayoutAtSpec{.face = face.value(),
                               .widthPx = WIDTHS_PX.at(index),
                               .layout = layout})) {
      ++mismatches;
      continue;
    }
    const auto lines = layout.lines();
    auto matches = lines.size() == expected.at(index).size();
    for (auto line = std::size_t{0}; matches && line < lines.size(); ++line) {
      matches = lines[line].textBegin == expected.at(index).at(line);
    }
    if (!matches) {
      ++mismatches;
    }
  }
  return mismatches;
}
}

TEST_CASE("two threads relayout the same paragraph and agree with the "
          "single-thread line starts")
{
  auto face = nacar::text::FontFace::load(nacar::test::paragraphTestFontBytes(),
                                          nacar::text::fonts::FontFile{});
  REQUIRE(face.has_value());
  const auto expected = LineStarts{lineStartsAt(face.value(), WIDTHS_PX[0]),
                                   lineStartsAt(face.value(), WIDTHS_PX[1])};
  REQUIRE(expected[0].size() > 1);
  REQUIRE(expected[0] != expected[1]);

  auto mismatches = std::array<std::size_t, 2>{};
  auto workers = std::vector<std::thread>{};
  for (auto worker = std::size_t{0}; worker < mismatches.size(); ++worker) {
    workers.emplace_back([&mismatches, &expected, worker] {
      mismatches.at(worker) = relayoutAll(expected);
    });
  }
  for (auto& thread : workers) {
    thread.join();
  }

  CHECK(mismatches[0] == 0);
  CHECK(mismatches[1] == 0);
}
