#include "allocation-counter.hxx"
#include "paragraphAllocFiles.hxx"
#include "text/font-face.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

namespace
{
constexpr double SIZE_PX = 16.0;
constexpr double NARROW_PX = 240.0;
constexpr double WIDE_PX = 480.0;
constexpr auto RELAYOUTS = std::size_t{200};
constexpr std::string_view PARAGRAPH =
    "The quick brown fox jumps over the lazy dog. Pack my box with five "
    "dozen liquor jugs; supercalifragilisticexpialidocious, wrapping the "
    "wine-glass with care.";

std::span<const std::byte> fontBytes()
{
  for (const auto& file : nacar::test::paragraphAllocFiles()) {
    if (file.name == "nacar-test-bidi.ttf") {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}

bool layoutAt(nacar::text::FontFace& face, double widthPx,
              nacar::text::ParagraphLayout& layout)
{
  const auto params = nacar::text::ParagraphParams{
      .face = face,
      .sizePx = SIZE_PX,
      .text = PARAGRAPH,
      .widthPx = widthPx,
      .direction = nacar::text::ParagraphDirection::automatic,
      .alignment = nacar::text::ParagraphAlignment::start};
  return nacar::text::layoutParagraph(params, layout).has_value();
}
}

TEST_CASE("the first layout of a fresh paragraph allocates, as a control")
{
  auto face = nacar::text::FontFace::load(fontBytes(), 0);
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  const auto before = nacar::test::allocationCount();
  const auto ok = layoutAt(face.value(), NARROW_PX, layout);
  CHECK(ok);
  CHECK(nacar::test::allocationCount() > before);
}

TEST_CASE("relayout at another width allocates no C++ heap memory")
{
  auto face = nacar::text::FontFace::load(fontBytes(), 0);
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  REQUIRE(layoutAt(face.value(), NARROW_PX, layout));
  REQUIRE(layoutAt(face.value(), WIDE_PX, layout));

  auto failures = std::size_t{0};
  const auto before = nacar::test::allocationCount();
  for (auto step = std::size_t{0}; step < RELAYOUTS; ++step) {
    const auto width = step % 2 == 0 ? WIDE_PX : NARROW_PX;
    failures +=
        layoutAt(face.value(), width, layout) ? std::size_t{0} : std::size_t{1};
  }
  const auto allocated = nacar::test::allocationCount() - before;

  CHECK(failures == 0);
  CHECK(allocated == 0);
}

TEST_CASE("relayout after a failed layout allocates no C++ heap memory")
{
  auto face = nacar::text::FontFace::load(fontBytes(), 0);
  REQUIRE(face.has_value());
  auto layout = nacar::text::ParagraphLayout{};
  REQUIRE(layoutAt(face.value(), WIDE_PX, layout));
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
  const auto ok = layoutAt(face.value(), NARROW_PX, layout);
  CHECK(ok);
  CHECK(nacar::test::allocationCount() == before);
}
