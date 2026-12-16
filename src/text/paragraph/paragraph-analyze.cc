#include "text/paragraph/paragraph-errors.hxx"
#include "text/paragraph/paragraph-state.hxx"
#include "text/paragraph/paragraph-types.hxx"
#include "text/shape-run.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <harfbuzz/hb.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string_view>
#include <tl/expected.hpp>

namespace nacar::text
{
namespace
{
constexpr std::size_t ISO_15924_TAG_LENGTH = 4;

bool isStrongScript(hb_script_t script)
{
  return script != HB_SCRIPT_COMMON && script != HB_SCRIPT_INHERITED &&
         script != HB_SCRIPT_UNKNOWN && script != HB_SCRIPT_INVALID;
}

Result<void> buildItems(std::string_view text, ParagraphState& state)
{
  state.items.clear();
  auto* functions = hb_unicode_funcs_get_default();
  const auto levels = state.bidi.levels();
  auto position = std::size_t{0};
  while (position < text.size()) {
    const auto decoded = decodeUtf8(text.substr(position));
    if (!decoded) {
      return fail(paragraph_errors::INVALID_UTF8);
    }
    const auto level = levels[position];
    const auto script = hb_unicode_script(functions, decoded->value);
    const auto startsItem =
        state.items.empty() || state.items.back().level != level ||
        (isStrongScript(script) &&
         isStrongScript(static_cast<hb_script_t>(state.items.back().script)) &&
         script != static_cast<hb_script_t>(state.items.back().script));
    if (startsItem) {
      state.items.push_back(
          ParagraphItem{.textBegin = static_cast<std::uint32_t>(position),
                        .textEnd = static_cast<std::uint32_t>(position +
                                                              decoded->size),
                        .glyphBegin = 0,
                        .glyphEnd = 0,
                        .level = level,
                        .script = static_cast<std::uint32_t>(
                            isStrongScript(script) ? script
                                                   : HB_SCRIPT_COMMON)});
    }
    else if (isStrongScript(script) && !isStrongScript(static_cast<hb_script_t>(
                                           state.items.back().script))) {
      state.items.back().script = static_cast<std::uint32_t>(script);
    }
    state.items.back().textEnd =
        static_cast<std::uint32_t>(position + decoded->size);
    position += decoded->size;
  }
  return {};
}
}

Result<void> analyzeParagraph(const ParagraphParams& params,
                              ParagraphState& state)
{
  state.shaped.clear();
  state.items.clear();
  if (params.text.empty()) {
    return {};
  }
  if (auto bidi = state.bidi.analyze(params.text, params.direction); !bidi) {
    return tl::unexpected<Error>{bidi.error()};
  }
  if (auto items = buildItems(params.text, state); !items) {
    return tl::unexpected<Error>{items.error()};
  }
  for (auto& item : state.items) {
    auto tag = std::array<char, ISO_15924_TAG_LENGTH + 1>{};
    hb_tag_to_string(hb_script_to_iso15924_tag(
                         static_cast<hb_script_t>(item.script)),
                     tag.data());
    const auto text =
        params.text.substr(item.textBegin, item.textEnd - item.textBegin);
    item.glyphBegin = static_cast<std::uint32_t>(state.shaped.size());
    const auto shaped =
        shapeRunInto(ShapeRunParams{.face = params.face,
                                    .sizePx = params.sizePx,
                                    .text = text,
                                    .direction = (item.level & 1U) != 0
                                                     ? TextDirection::rtl
                                                     : TextDirection::ltr,
                                    .script =
                                        std::string_view(tag.data(),
                                                         ISO_15924_TAG_LENGTH),
                                    .language = {},
                                    .features = {}},
                     ShapeRunOutput{.scratch = state.shapeScratch,
                                    .glyphs = state.shapeOutput});
    if (!shaped) {
      return tl::unexpected<Error>{shaped.error()};
    }
    for (auto glyph : state.shapeOutput) {
      glyph.cluster += item.textBegin;
      state.shaped.push_back(glyph);
    }
    item.glyphEnd = static_cast<std::uint32_t>(state.shaped.size());
  }
  return {};
}
}
