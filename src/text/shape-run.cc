#include "text/shape-run.hxx"

#include "text/font-errors.hxx"
#include "text/font-face.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <harfbuzz/hb.h>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <nacar/base/text/utf8.hxx>
#include <span>
#include <string_view>
#include <tl/expected.hpp>
#include <vector>

namespace nacar::text
{
namespace
{
constexpr std::size_t ISO_15924_TAG_LENGTH = 4;
constexpr std::size_t BCP_47_MAX_SUBTAG_LENGTH = 8;
constexpr std::size_t OPENTYPE_TAG_LENGTH = 4;

bool isAsciiLower(char value)
{
  return value >= 'a' && value <= 'z';
}

bool isAsciiUpper(char value)
{
  return value >= 'A' && value <= 'Z';
}

bool isAsciiDigit(char value)
{
  return value >= '0' && value <= '9';
}

bool isIso15924Tag(std::string_view tag)
{
  return tag.size() == ISO_15924_TAG_LENGTH && isAsciiUpper(tag[0]) &&
         std::ranges::all_of(tag.substr(1), isAsciiLower);
}

bool isBcp47Tag(std::string_view tag)
{
  std::size_t subtagLength = 0;
  for (const auto value : tag) {
    if (value == '-') {
      if (subtagLength == 0) {
        return false;
      }
      subtagLength = 0;
    }
    else if (isAsciiLower(value) || isAsciiUpper(value) ||
             isAsciiDigit(value)) {
      ++subtagLength;
      if (subtagLength > BCP_47_MAX_SUBTAG_LENGTH) {
        return false;
      }
    }
    else {
      return false;
    }
  }
  return subtagLength > 0;
}

bool isOpenTypeTag(std::string_view tag)
{
  return tag.size() == OPENTYPE_TAG_LENGTH &&
         std::ranges::all_of(tag, [](char value) {
           return value >= ' ' && value <= '~';
         });
}

hb_tag_t toHarfBuzzTag(std::string_view tag)
{
  const auto characters = std::span<const char>(tag);
  return hb_tag_from_string(characters.data(),
                            static_cast<int>(characters.size()));
}

hb_language_t toHarfBuzzLanguage(std::string_view language)
{
  if (language.empty()) {
    return HB_LANGUAGE_INVALID;
  }
  const auto characters = std::span<const char>(language);
  return hb_language_from_string(characters.data(),
                                 static_cast<int>(characters.size()));
}

hb_feature_t toHarfBuzzFeature(const OpenTypeFeature& feature)
{
  return hb_feature_t{.tag = toHarfBuzzTag(feature.tag),
                      .value = feature.value,
                      .start = HB_FEATURE_GLOBAL_START,
                      .end = HB_FEATURE_GLOBAL_END};
}
}

void HarfBuzzBufferDeleter::operator()(hb_buffer_t* buffer) const noexcept
{
  hb_buffer_destroy(buffer);
}

ShapeScratch::ShapeScratch() : buffer_{hb_buffer_create()} {}

ShapeScratch::ShapeScratch(ShapeScratch&& other) noexcept = default;

ShapeScratch& ShapeScratch::operator=(ShapeScratch&& other) noexcept = default;

ShapeScratch::~ShapeScratch() = default;

hb_buffer_t* ShapeScratch::harfBuzzBuffer() const noexcept
{
  return buffer_.get();
}

Result<void> shapeRunInto(const ShapeRunParams& params, ShapeRunOutput output)
{
  output.glyphs.clear();
  if (params.text.size() >
      static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max())) {
    return fail(font_errors::TEXT_TOO_LONG);
  }
  if (!isValidUtf8(params.text)) {
    return fail(text_errors::INVALID_UTF8);
  }
  const auto scale = fontScaleFromPixels(params.sizePx);
  if (!scale) {
    return tl::unexpected<Error>{scale.error()};
  }
  if (!isIso15924Tag(params.script)) {
    return fail(font_errors::INVALID_SCRIPT);
  }
  if (!params.language.empty() && !isBcp47Tag(params.language)) {
    return fail(font_errors::INVALID_LANGUAGE);
  }
  for (const auto& feature : params.features) {
    if (!isOpenTypeTag(feature.tag)) {
      return fail(font_errors::INVALID_FEATURE);
    }
  }

  if (params.text.empty()) {
    return {};
  }

  auto* font = params.face.harfBuzzFont();
  hb_font_set_scale(font, scale.value(), scale.value());

  auto* buffer = output.scratch.harfBuzzBuffer();
  hb_buffer_clear_contents(buffer);
  const auto text = std::span<const char>(params.text);
  const auto length = static_cast<int>(text.size());
  hb_buffer_add_utf8(buffer, text.data(), length, 0, length);
  hb_buffer_set_direction(buffer, params.direction == TextDirection::ltr
                                      ? HB_DIRECTION_LTR
                                      : HB_DIRECTION_RTL);
  hb_buffer_set_script(buffer, hb_script_from_iso15924_tag(
                                   toHarfBuzzTag(params.script)));
  hb_buffer_set_language(buffer, toHarfBuzzLanguage(params.language));

  auto features = std::vector<hb_feature_t>{};
  features.reserve(params.features.size());
  for (const auto& feature : params.features) {
    features.push_back(toHarfBuzzFeature(feature));
  }
  hb_shape(font, buffer, features.data(),
           static_cast<unsigned int>(features.size()));
  if (!hb_buffer_allocation_successful(buffer)) {
    return fail(font_errors::SHAPE_FAILED);
  }

  const auto count = hb_buffer_get_length(buffer);
  const auto* infos = hb_buffer_get_glyph_infos(buffer, nullptr);
  const auto* positions = hb_buffer_get_glyph_positions(buffer, nullptr);
  output.glyphs.reserve(count);
  for (unsigned int index = 0; index < count; ++index) {
    output.glyphs.push_back(ShapedGlyph{.glyphId = infos[index].codepoint,
                                        .cluster = infos[index].cluster,
                                        .xAdvance = positions[index].x_advance,
                                        .yAdvance = positions[index].y_advance,
                                        .xOffset = positions[index].x_offset,
                                        .yOffset = positions[index].y_offset});
  }
  return {};
}

Result<std::vector<ShapedGlyph>> shapeRun(const ShapeRunParams& params)
{
  auto scratch = ShapeScratch{};
  auto glyphs = std::vector<ShapedGlyph>{};
  const auto shaped = shapeRunInto(params, ShapeRunOutput{.scratch = scratch,
                                                          .glyphs = glyphs});
  if (!shaped) {
    return tl::unexpected<Error>{shaped.error()};
  }
  return glyphs;
}
}
