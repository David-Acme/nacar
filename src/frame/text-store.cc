#include "frame/text-store.hxx"

#include "frame/text-store-errors.hxx"
#include "render/atlas/atlas-errors.hxx"
#include "render/atlas/atlas.hxx"
#include "render/display-list.hxx"
#include "scene/scene.hxx"
#include "text/font-face.hxx"
#include "text/glyph-cache.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/paragraph/paragraph-types.hxx"
#include "text/rasterize-glyph.hxx"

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
                                         std::uint32_t faceIndex)
{
  auto face = text::FontFace::load(bytes, faceIndex);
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
  auto probe = text::layoutParagraph(
      text::ParagraphParams{
          .face = *fonts_[spec.font],
          .sizePx = static_cast<double>(sizeRaw) / SIZE_UNITS_PER_DP,
          .text = spec.text,
          .widthPx = text::MAX_LAYOUT_WIDTH_PX,
          .direction = text::ParagraphDirection::automatic,
          .alignment = text::ParagraphAlignment::start,
      },
      scratch_);
  if (!probe.has_value()) {
    return probe;
  }
  auto& binding = bindingFor(spec.resource);
  binding.text.assign(spec.text);
  binding.font = spec.font;
  binding.sizeRaw = sizeRaw;
  binding.version += 1U;
  binding.laidOut = false;
  return {};
}

MeasureFunction TextStore::measureOf(std::uint32_t resource)
{
  return MeasureFunction{
      .callback = &measureCallback,
      .context = &bindingFor(resource),
  };
}

scene::PaintExtent TextStore::extentOf(std::uint32_t resource)
{
  return scene::PaintExtent{
      .callback = &extentCallback,
      .context = &bindingFor(resource),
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
  if (auto laid = layoutFor(*binding, request.bounds.width); !laid) {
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
    if (alpha.empty()) {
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
        .alpha = alpha,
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
  const auto& binding = *static_cast<Binding*>(context);
  return binding.owner->measure(binding, request);
}

Result<Frame> TextStore::extentCallback(void* context, const Frame& frame)
{
  auto& binding = *static_cast<Binding*>(context);
  if (auto laid = binding.owner->layoutFor(binding, frame.width); !laid) {
    return tl::unexpected<Error>{laid.error()};
  }
  return binding.ink;
}

Size TextStore::measure(const Binding& binding, const MeasureRequest& request)
{
  if (binding.font == NO_FONT || binding.text.empty()) {
    return Size{};
  }
  auto width = text::MAX_LAYOUT_WIDTH_PX;
  if (request.width.mode != MeasureMode::undefined) {
    width = static_cast<double>(request.width.points);
  }
  if (const auto laid =
          text::layoutParagraph(paramsOf(binding, clampWidth(width)), scratch_);
      !laid) {
    return Size{.width = std::numeric_limits<float>::quiet_NaN(),
                .height = std::numeric_limits<float>::quiet_NaN()};
  }
  return Size{
      .width = std::ceil(static_cast<float>(unitsToPixels(scratch_.width()))),
      .height = std::ceil(static_cast<float>(unitsToPixels(scratch_.height()))),
  };
}

Result<void> TextStore::layoutFor(Binding& binding, float width)
{
  if (binding.font == NO_FONT || binding.text.empty()) {
    binding.ink = Frame{};
    return {};
  }
  const auto widthPx = clampWidth(static_cast<double>(width));
  if (binding.laidOut && binding.laidOutVersion == binding.version &&
      binding.laidOutWidth == widthPx) {
    return {};
  }
  binding.laidOut = false;
  if (binding.layout == nullptr) {
    binding.layout = std::make_unique<text::ParagraphLayout>();
  }
  if (const auto laid =
          text::layoutParagraph(paramsOf(binding, widthPx), *binding.layout);
      !laid) {
    return laid;
  }
  auto ink = inkOf(binding);
  if (!ink.has_value()) {
    return tl::unexpected<Error>{ink.error()};
  }
  binding.ink = *ink;
  binding.laidOut = true;
  binding.laidOutVersion = binding.version;
  binding.laidOutWidth = widthPx;
  return {};
}

Result<Frame> TextStore::inkOf(const Binding& binding)
{
  auto any = false;
  auto left = std::int64_t{0};
  auto top = std::int64_t{0};
  auto right = std::int64_t{0};
  auto bottom = std::int64_t{0};
  const auto sizePx = static_cast<double>(binding.sizeRaw) / SIZE_UNITS_PER_DP;
  for (const auto& glyph : binding.layout->glyphs()) {
    if (auto rasterized = text::rasterizeGlyph(
            text::RasterizeGlyphParams{
                .face = *fonts_[binding.font],
                .glyphId = glyph.glyphId,
                .sizePx = sizePx,
                .subpixelX = 0U,
            },
            metrics_);
        !rasterized) {
      return tl::unexpected<Error>{rasterized.error()};
    }
    if (metrics_.width == 0 || metrics_.height == 0) {
      continue;
    }
    const auto x0 = roundedPixels(glyph.x) + metrics_.bearingX;
    const auto y0 = roundedPixels(glyph.y) - metrics_.bearingY;
    const auto x1 = x0 + static_cast<std::int64_t>(metrics_.width);
    const auto y1 = y0 + static_cast<std::int64_t>(metrics_.height);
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

text::ParagraphParams TextStore::paramsOf(const Binding& binding,
                                          double widthPx)
{
  return text::ParagraphParams{
      .face = *fonts_[binding.font],
      .sizePx = static_cast<double>(binding.sizeRaw) / SIZE_UNITS_PER_DP,
      .text = binding.text,
      .widthPx = widthPx,
      .direction = text::ParagraphDirection::automatic,
      .alignment = text::ParagraphAlignment::start,
  };
}

Result<text::CachedGlyph> TextStore::glyphFor(const Binding& binding,
                                              const text::PlacedGlyph& glyph)
{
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
    if (spares_.empty()) {
      spares_.reserve(bindings_.size());
      spares_.push_back(std::make_unique<Binding>());
    }
    slot = std::move(spares_.back());
    spares_.pop_back();
    slot->owner = this;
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
  static_cast<TextStore*>(context)->release(resource);
}

void TextStore::release(std::uint32_t resource)
{
  const auto found = bindings_.find(resource);
  if (found == bindings_.end()) {
    return;
  }
  auto binding = std::move(found->second);
  bindings_.erase(found);
  *binding = Binding{};
  binding->owner = this;
  spares_.push_back(std::move(binding));
}

TextStore::Binding* TextStore::findBinding(std::uint32_t resource)
{
  const auto found = bindings_.find(resource);
  return found == bindings_.end() ? nullptr : found->second.get();
}
}
