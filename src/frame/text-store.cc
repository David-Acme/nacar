#include "frame/text-store.hxx"

#include "frame/text-store-errors.hxx"
#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/atlas.hxx"
#include "render/display-list.hxx"
#include "scene/scene.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/glyph-cache.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-types.hxx"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/measure.hxx>
#include <span>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::frame
{
namespace
{
constexpr double SIZE_UNITS_PER_DP = 64.0;
constexpr float MIN_TEXT_SIZE_DP = 1.0F;
constexpr float MAX_TEXT_SIZE_DP = 1024.0F;

double clampWidth(double width)
{
  if (!(width > 0.0)) {
    return 0.0;
  }
  return std::min(width, text::MAX_LAYOUT_WIDTH_PX);
}

double unitsToPixels(std::int32_t units)
{
  return static_cast<double>(units) /
         static_cast<double>(text::POSITION_UNITS_PER_PIXEL);
}

std::int64_t roundedPixels(std::int32_t units)
{
  return static_cast<std::int64_t>(std::floor(unitsToPixels(units) + 0.5));
}

bool validSize(float sizeDp)
{
  return std::isfinite(sizeDp) && sizeDp >= MIN_TEXT_SIZE_DP &&
         sizeDp <= MAX_TEXT_SIZE_DP;
}
}

Result<std::unique_ptr<TextStore>>
TextStore::create(const render::AtlasConfig& config)
{
  auto glyphs = text::GlyphCache::create(config);
  if (!glyphs.has_value()) {
    return tl::unexpected<Error>{glyphs.error()};
  }
  return std::make_unique<TextStore>(std::move(glyphs).value());
}

TextStore::TextStore(text::GlyphCache&& glyphs) : glyphs_{std::move(glyphs)} {}

TextStore::~TextStore() = default;

Result<std::uint32_t> TextStore::addFont(std::span<const std::byte> bytes,
                                         const text::fonts::FontFile& file)
{
  auto face = text::FontFace::load(bytes, file);
  if (!face.has_value()) {
    return tl::unexpected<Error>{face.error()};
  }
  fonts_.push_back(std::make_unique<text::FontFace>(std::move(face).value()));
  return static_cast<std::uint32_t>(fonts_.size() - 1U);
}

Result<void> TextStore::setText(const TextSpec& spec)
{
  if (!validSize(spec.sizeDp)) {
    return fail(frame_errors::INVALID_TEXT_SIZE);
  }
  if (spec.font >= fonts_.size()) {
    return fail(frame_errors::UNKNOWN_FONT);
  }
  const auto sizeRaw = static_cast<std::uint32_t>(
      std::round(static_cast<double>(spec.sizeDp) * SIZE_UNITS_PER_DP));
  const auto created = findBinding(spec.resource) == nullptr;
  auto& binding = bindingFor(spec.resource);
  if (binding.layout == nullptr) {
    binding.layout = std::make_unique<text::ParagraphLayout>();
  }
  binding.laidOut = false;
  binding.inked = false;
  ++layouts_;
  if (const auto laid = text::layoutParagraph(
          paramsOf(ParagraphInput{.font = spec.font,
                                  .sizeRaw = sizeRaw,
                                  .text = spec.text,
                                  .widthPx = text::MAX_LAYOUT_WIDTH_PX}),
          *binding.layout);
      !laid) {
    if (created) {
      bindings_.erase(spec.resource);
    }
    return laid;
  }
  binding.text.assign(spec.text);
  binding.font = spec.font;
  binding.sizeRaw = sizeRaw;
  binding.version += 1U;
  binding.laidOut = true;
  binding.laidOutVersion = binding.version;
  binding.laidOutWidth = text::MAX_LAYOUT_WIDTH_PX;
  return {};
}

MeasureFunction TextStore::measureOf(std::uint32_t resource)
{
  return MeasureFunction{
      .callback = &measureCallback,
      .context = this,
      .key = resource,
  };
}

scene::PaintExtent TextStore::extentOf(std::uint32_t resource)
{
  return scene::PaintExtent{
      .callback = &extentCallback,
      .context = this,
      .key = resource,
  };
}

void TextStore::beginFrame() noexcept
{
  glyphs_.beginFrame();
}

Result<void> TextStore::emitGlyphs(const GlyphRequest& request,
                                   std::vector<render::MaskRecord>& out)
{
  auto* binding = findBinding(request.resource);
  if (binding == nullptr || binding->font == NO_FONT || binding->text.empty() ||
      request.colour.alpha == 0) {
    return {};
  }
  if (const auto laid = layoutFor(*binding, request.bounds.width); !laid) {
    return laid;
  }
  const auto originX = static_cast<std::int64_t>(std::floor(request.bounds.x));
  const auto originY = static_cast<std::int64_t>(std::floor(request.bounds.y));
  const auto plotSize = glyphs_.atlas().config().plotSize;
  for (const auto& glyph : binding->layout->glyphs()) {
    auto cached = glyphFor(*binding, glyph);
    if (!cached.has_value()) {
      return tl::unexpected<Error>{cached.error()};
    }
    const auto& location = cached->location;
    if (location.width == 0 || location.height == 0) {
      continue;
    }
    const auto alpha = glyphs_.atlas().pixelsAt(location);
    const auto glyphBytes =
        static_cast<std::size_t>(location.height - 1U) * plotSize +
        location.width;
    if (alpha.size() < glyphBytes) {
      return fail(render_errors::ATLAS_INVALID_PAGE);
    }
    out.push_back(render::MaskRecord{
        .x = static_cast<std::int32_t>(originX + roundedPixels(glyph.x) +
                                       cached->bearingX),
        .y = static_cast<std::int32_t>(originY + roundedPixels(glyph.y) -
                                       cached->bearingY),
        .width = location.width,
        .height = location.height,
        .stride = plotSize,
        .alpha = alpha.first(glyphBytes),
        .color = request.colour,
        .clip = request.clip,
    });
  }
  return {};
}

std::uint64_t TextStore::plotEvictions() const noexcept
{
  return glyphs_.plotEvictions();
}

std::span<const render::AtlasUpload> TextStore::takeUploads()
{
  return glyphs_.takeUploads();
}

const render::Atlas& TextStore::atlas() const noexcept
{
  return glyphs_.atlas();
}

Size TextStore::measureCallback(void* context, const MeasureRequest& request)
{
  auto& store = *static_cast<TextStore*>(context);
  auto* binding = store.findBinding(request.key);
  return binding == nullptr ? Size{} : store.measure(*binding, request);
}

Result<Frame>
TextStore::extentCallback(void* context,
                          const scene::PaintExtentRequest& request)
{
  auto& store = *static_cast<TextStore*>(context);
  auto* binding = store.findBinding(request.key);
  if (binding == nullptr) {
    return Frame{};
  }
  if (const auto laid = store.layoutFor(*binding, request.bounds.width);
      !laid) {
    return tl::unexpected<Error>{laid.error()};
  }
  return binding->ink;
}

Size TextStore::measure(Binding& binding, const MeasureRequest& request)
{
  if (binding.font == NO_FONT || binding.text.empty()) {
    return Size{};
  }
  if (binding.measured && binding.measuredVersion == binding.version &&
      binding.measuredWidth.mode == request.width.mode &&
      binding.measuredWidth.points == request.width.points) {
    return binding.measuredSize;
  }
  auto width = text::MAX_LAYOUT_WIDTH_PX;
  if (request.width.mode != MeasureMode::undefined) {
    width = static_cast<double>(request.width.points);
  }
  const auto widthPx = clampWidth(width);
  if (!reusable(binding, widthPx)) {
    if (const auto laid = layoutAt(binding, widthPx); !laid) {
      return Size{.width = std::numeric_limits<float>::quiet_NaN(),
                  .height = std::numeric_limits<float>::quiet_NaN()};
    }
  }
  const auto& layout = *binding.layout;
  binding.measured = true;
  binding.measuredVersion = binding.version;
  binding.measuredWidth = request.width;
  binding.measuredSize = Size{
      .width = std::ceil(static_cast<float>(unitsToPixels(layout.width()))),
      .height = std::ceil(static_cast<float>(unitsToPixels(layout.height()))),
  };
  return binding.measuredSize;
}

Result<void> TextStore::layoutFor(Binding& binding, float width)
{
  if (binding.font == NO_FONT || binding.text.empty()) {
    binding.ink = Frame{};
    return {};
  }
  const auto widthPx = clampWidth(static_cast<double>(width));
  if (!reusable(binding, widthPx)) {
    if (const auto laid = layoutAt(binding, widthPx); !laid) {
      return laid;
    }
  }
  if (!binding.inked) {
    auto ink = inkOf(binding);
    if (!ink.has_value()) {
      return tl::unexpected<Error>{ink.error()};
    }
    binding.ink = *ink;
    binding.inked = true;
  }
  return {};
}

Result<void> TextStore::layoutAt(Binding& binding, double widthPx)
{
  if (binding.layout == nullptr) {
    binding.layout = std::make_unique<text::ParagraphLayout>();
  }
  binding.laidOut = false;
  binding.inked = false;
  ++layouts_;
  if (const auto laid =
          text::layoutParagraph(paramsOf(
                                    ParagraphInput{.font = binding.font,
                                                   .sizeRaw = binding.sizeRaw,
                                                   .text = binding.text,
                                                   .widthPx = widthPx}),
                                *binding.layout);
      !laid) {
    return laid;
  }
  binding.laidOut = true;
  binding.laidOutVersion = binding.version;
  binding.laidOutWidth = widthPx;
  return {};
}

bool TextStore::reusable(const Binding& binding, double widthPx) const
{
  if (!binding.laidOut || binding.laidOutVersion != binding.version) {
    return false;
  }
  if (binding.laidOutWidth == widthPx) {
    return true;
  }
  return !binding.layout->rightToLeft() &&
         binding.layout->lines().size() == 1 &&
         static_cast<std::int64_t>(
             std::llround(widthPx * text::POSITION_UNITS_PER_PIXEL)) >=
             binding.layout->width();
}

Result<Frame> TextStore::inkOf(const Binding& binding)
{
  auto any = false;
  auto left = std::int64_t{0};
  auto top = std::int64_t{0};
  auto right = std::int64_t{0};
  auto bottom = std::int64_t{0};
  for (const auto& glyph : binding.layout->glyphs()) {
    auto cached = glyphFor(binding, glyph);
    if (!cached.has_value()) {
      return tl::unexpected<Error>{cached.error()};
    }
    const auto& location = cached->location;
    if (location.width == 0 || location.height == 0) {
      continue;
    }
    const auto x0 = roundedPixels(glyph.x) + cached->bearingX;
    const auto y0 = roundedPixels(glyph.y) - cached->bearingY;
    const auto x1 = x0 + static_cast<std::int64_t>(location.width);
    const auto y1 = y0 + static_cast<std::int64_t>(location.height);
    if (!any) {
      left = x0;
      top = y0;
      right = x1;
      bottom = y1;
      any = true;
      continue;
    }
    left = std::min(left, x0);
    top = std::min(top, y0);
    right = std::max(right, x1);
    bottom = std::max(bottom, y1);
  }
  if (!any) {
    return Frame{};
  }
  return Frame{
      .x = static_cast<float>(left),
      .y = static_cast<float>(top),
      .width = static_cast<float>(right - left),
      .height = static_cast<float>(bottom - top),
  };
}

text::ParagraphParams TextStore::paramsOf(const ParagraphInput& input) const
{
  return text::ParagraphParams{
      .face = *fonts_[input.font],
      .sizePx = static_cast<double>(input.sizeRaw) / SIZE_UNITS_PER_DP,
      .text = input.text,
      .widthPx = input.widthPx,
      .direction = text::ParagraphDirection::automatic,
      .alignment = text::ParagraphAlignment::start,
  };
}

Result<text::CachedGlyph> TextStore::glyphFor(const Binding& binding,
                                              const text::PlacedGlyph& glyph)
{
  ++glyphLookups_;
  return glyphs_.lookupOrRasterize(*fonts_[binding.font],
                                   text::GlyphKey{
                                       .faceKey = binding.font,
                                       .glyphId = glyph.glyphId,
                                       .sizeRaw = binding.sizeRaw,
                                       .subpixel = 0U,
                                   });
}

TextStore::Binding& TextStore::bindingFor(std::uint32_t resource)
{
  auto& slot = bindings_[resource];
  if (slot == nullptr) {
    slot = std::make_unique<Binding>();
    slot->resource = resource;
  }
  return *slot;
}

scene::ResourceRelease TextStore::releaseOf()
{
  return scene::ResourceRelease{.callback = &releaseCallback, .context = this};
}

void TextStore::releaseCallback(void* context, std::uint32_t resource)
{
  static_cast<TextStore*>(context)->bindings_.erase(resource);
}

TextStore::Binding* TextStore::findBinding(std::uint32_t resource)
{
  const auto found = bindings_.find(resource);
  return found == bindings_.end() ? nullptr : found->second.get();
}
}
