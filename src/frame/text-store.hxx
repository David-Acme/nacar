#pragma once

#include "render/atlas/atlas.hxx"
#include "render/display-list.hxx"
#include "scene/scene.hxx"
#include "text/font-face.hxx"
#include "text/glyph-cache.hxx"
#include "text/paragraph/paragraph-layout.hxx"
#include "text/rasterize-glyph.hxx"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/layout/layout-tree.hxx>
#include <nacar/layout/measure.hxx>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::frame
{
struct TextSpec
{
  std::uint32_t resource = 0;
  std::uint32_t font = 0;
  float sizeDp = 0.0F;
  std::string_view text;
};

struct GlyphRequest
{
  std::uint32_t resource = 0;
  Frame bounds{};
  render::Color colour{};
  render::RoundedRect clip{};
};

inline constexpr auto NO_FONT = std::numeric_limits<std::uint32_t>::max();

class TextStore final
{
public:
  static Result<std::unique_ptr<TextStore>>
  create(const render::AtlasConfig& config);

  explicit TextStore(text::GlyphCache&& glyphs);
  TextStore(const TextStore&) = delete;
  TextStore& operator=(const TextStore&) = delete;
  TextStore(TextStore&&) = delete;
  TextStore& operator=(TextStore&&) = delete;
  ~TextStore();

  Result<std::uint32_t> addFont(std::span<const std::byte> bytes,
                                std::uint32_t faceIndex);
  Result<void> setText(const TextSpec& spec);
  MeasureFunction measureOf(std::uint32_t resource);
  scene::PaintExtent extentOf(std::uint32_t resource);
  scene::ResourceRelease releaseOf();
  std::size_t bindingCount() const noexcept { return bindings_.size(); }
  void beginFrame() noexcept;
  Result<void> emitGlyphs(const GlyphRequest& request,
                          std::vector<render::MaskRecord>& out);
  std::uint64_t plotEvictions() const noexcept;
  std::span<const render::AtlasUpload> takeUploads();
  const render::Atlas& atlas() const noexcept;

private:
  struct Binding
  {
    TextStore* owner = nullptr;
    std::uint32_t resource = 0;
    std::string text;
    std::uint32_t font = NO_FONT;
    std::uint32_t sizeRaw = 0;
    std::uint64_t version = 0;
    std::unique_ptr<text::ParagraphLayout> layout;
    bool laidOut = false;
    std::uint64_t laidOutVersion = 0;
    double laidOutWidth = 0.0;
    Frame ink{};
  };

  static Size measureCallback(void* context, const MeasureRequest& request);
  static Result<Frame> extentCallback(void* context, const Frame& frame);
  static void releaseCallback(void* context, std::uint32_t resource);
  void release(std::uint32_t resource);

  Binding& bindingFor(std::uint32_t resource);
  Binding* findBinding(std::uint32_t resource);
  Size measure(const Binding& binding, const MeasureRequest& request);
  Result<void> layoutFor(Binding& binding, float width);
  Result<Frame> inkOf(const Binding& binding);
  text::ParagraphParams paramsOf(const Binding& binding, double widthPx);
  Result<text::CachedGlyph> glyphFor(const Binding& binding,
                                     const text::PlacedGlyph& glyph);

  std::vector<std::unique_ptr<text::FontFace>> fonts_;
  text::GlyphCache glyphs_;
  text::ParagraphLayout scratch_;
  std::map<std::uint32_t, std::unique_ptr<Binding>> bindings_;
  std::vector<std::unique_ptr<Binding>> spares_;
  text::GlyphBitmap metrics_{};
};
}
