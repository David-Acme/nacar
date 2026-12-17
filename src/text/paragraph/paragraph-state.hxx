#pragma once

#include "text/paragraph/paragraph-bidi.hxx"
#include "text/paragraph/paragraph-types.hxx"
#include "text/shape-run.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::text
{
struct ParagraphItem
{
  std::uint32_t textBegin;
  std::uint32_t textEnd;
  std::uint32_t glyphBegin;
  std::uint32_t glyphEnd;
  std::uint8_t level;
  std::uint32_t script;
};

struct ParagraphState
{
  BidiParagraph bidi;
  ShapeScratch shapeScratch;
  std::vector<ShapedGlyph> shapeOutput;
  std::vector<ParagraphItem> items;
  std::vector<ShapedGlyph> shaped;
  std::vector<char> lineBreaks;
  std::vector<std::uint8_t> breakAfter;
  std::vector<std::uint32_t> contentEnd;
  std::vector<std::int64_t> advancePrefix;
  std::vector<BidiRun> runs;
  std::vector<ParagraphLine> lines;
  std::vector<PlacedGlyph> glyphs;
  std::vector<GraphemeCell> cells;
  std::size_t textSize = 0;
  std::int32_t ascent = 0;
  std::int32_t descent = 0;
  std::int32_t lineHeight = 0;
  std::int32_t width = 0;
  std::int32_t height = 0;
  bool rightToLeft = false;
};

Result<void> analyzeParagraph(const ParagraphParams& params,
                              ParagraphState& state);
Result<void> breakParagraph(const ParagraphParams& params,
                            ParagraphState& state);
Result<void> placeParagraph(const ParagraphParams& params,
                            ParagraphState& state);
}
