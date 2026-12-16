#include "text/paragraph/paragraph-layout.hxx"

#include "text/font-face.hxx"
#include "text/paragraph/paragraph-errors.hxx"
#include "text/paragraph/paragraph-state.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/utf8.hxx>
#include <span>
#include <string_view>
#include <tl/expected.hpp>

namespace nacar::text
{
namespace
{
constexpr std::size_t MAX_TEXT_BYTES =
    static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max());

Result<void> runStages(const ParagraphParams& params, ParagraphState& state)
{
  if (auto scale = fontScaleFromPixels(params.sizePx); !scale) {
    return tl::unexpected<Error>{scale.error()};
  }
  if (!std::isfinite(params.widthPx) || params.widthPx < 0.0 ||
      params.widthPx > MAX_LAYOUT_WIDTH_PX) {
    return fail(paragraph_errors::INVALID_WIDTH);
  }
  if (params.text.size() > MAX_TEXT_BYTES) {
    return fail(paragraph_errors::TEXT_TOO_LONG);
  }
  if (!isValidUtf8(params.text)) {
    return fail(paragraph_errors::INVALID_UTF8);
  }
  state.textSize = params.text.size();
  if (auto analyzed = analyzeParagraph(params, state); !analyzed) {
    return analyzed;
  }
  if (auto broken = breakParagraph(params, state); !broken) {
    return broken;
  }
  return placeParagraph(params, state);
}
}

std::span<const ParagraphLine> ParagraphLayout::lines() const noexcept
{
  return state_.lines;
}

std::span<const PlacedGlyph> ParagraphLayout::glyphs() const noexcept
{
  return state_.glyphs;
}

std::span<const GraphemeCell> ParagraphLayout::cells() const noexcept
{
  return state_.cells;
}

std::int32_t ParagraphLayout::ascent() const noexcept
{
  return state_.ascent;
}

std::int32_t ParagraphLayout::descent() const noexcept
{
  return state_.descent;
}

std::int32_t ParagraphLayout::lineHeight() const noexcept
{
  return state_.lineHeight;
}

std::int32_t ParagraphLayout::width() const noexcept
{
  return state_.width;
}

std::int32_t ParagraphLayout::height() const noexcept
{
  return state_.height;
}

bool ParagraphLayout::rightToLeft() const noexcept
{
  return state_.rightToLeft;
}

std::size_t ParagraphLayout::textSize() const noexcept
{
  return state_.textSize;
}

Result<void> layoutParagraph(const ParagraphParams& params,
                             ParagraphLayout& layout)
{
  auto& state = layout.state_;
  auto laid = runStages(params, state);
  if (!laid) {
    state.lines.clear();
    state.glyphs.clear();
    state.cells.clear();
    state.ascent = 0;
    state.descent = 0;
    state.lineHeight = 0;
    state.width = 0;
    state.height = 0;
    state.rightToLeft = false;
    state.textSize = 0;
  }
  return laid;
}
}
