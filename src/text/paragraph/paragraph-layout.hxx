#pragma once

#include "text/paragraph/paragraph-state.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::text
{
class ParagraphLayout
{
public:
  std::span<const ParagraphLine> lines() const noexcept;
  std::span<const PlacedGlyph> glyphs() const noexcept;
  std::span<const GraphemeCell> cells() const noexcept;
  std::int32_t ascent() const noexcept;
  std::int32_t descent() const noexcept;
  std::int32_t lineHeight() const noexcept;
  std::int32_t width() const noexcept;
  std::int32_t height() const noexcept;
  bool rightToLeft() const noexcept;
  std::size_t textSize() const noexcept;

private:
  friend Result<void> layoutParagraph(const ParagraphParams& params,
                                      ParagraphLayout& layout);
  ParagraphState state_;
};

Result<void> layoutParagraph(const ParagraphParams& params,
                             ParagraphLayout& layout);
}
