#pragma once

#include "render/atlas/atlas.hxx"
#include "render/display-list.hxx"
#include "scene/scene.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-query.hxx"
#include "text/glyph-cache.hxx"
#include "text/paragraph/paragraph-layout.hxx"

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
                                const text::fonts::FontFile& file);
  Result<void> setText(const TextSpec& spec);
  MeasureFunction measureOf(std::uint32_t resource);
  scene::PaintExtent extentOf(std::uint32_t resource);
  scene::ResourceRelease releaseOf();
  std::size_t bindingCount() const noexcept { return bindings_.size(); }
  void beginFrame() noexcept;
  Result<void> emitGlyphs(const GlyphRequest& request,
                          std::vector<render::MaskRecord>& out);
  std::uint64_t plotEvictions() const noexcept;
  std::uint64_t layouts() const noexcept { return layouts_; }
  std::uint64_t rasterizations() const noexcept
  {
    return glyphs_.rasterizations();
  }
  std::uint64_t glyphLookups() const noexcept { return glyphLookups_; }
  std::span<const render::AtlasUpload> takeUploads();
  const render::Atlas& atlas() const noexcept;

private:
  struct Binding
  {
    std::uint32_t resource = 0;
    std::string text;
    std::uint32_t font = NO_FONT;
    std::uint32_t sizeRaw = 0;
    std::uint64_t version = 0;
    std::unique_ptr<text::ParagraphLayout> layout;
    bool laidOut = false;
    std::uint64_t laidOutVersion = 0;
    double laidOutWidth = 0.0;
    bool inked = false;
    Frame ink{};
    bool measured = false;
    std::uint64_t measuredVersion = 0;
    Constraint measuredWidth{};
    Size measuredSize{};
  };

  static Size measureCallback(void* context, const MeasureRequest& request);
  static Result<Frame> extentCallback(void* context,
                                      const scene::PaintExtentRequest& request);
  static void releaseCallback(void* context, std::uint32_t resource);

  Binding& bindingFor(std::uint32_t resource);
  Binding* findBinding(std::uint32_t resource);
  Size measure(Binding& binding, const MeasureRequest& request);
  bool reusable(const Binding& binding, double widthPx) const;
  Result<void> layoutFor(Binding& binding, float width);
  Result<void> layoutAt(Binding& binding, double widthPx);
  Result<Frame> inkOf(const Binding& binding);
  struct ParagraphInput
  {
    std::uint32_t font;
    std::uint32_t sizeRaw;
    std::string_view text;
    double widthPx;
  };
  text::ParagraphParams paramsOf(const ParagraphInput& input) const;
  Result<text::CachedGlyph> glyphFor(const Binding& binding,
                                     const text::PlacedGlyph& glyph);

  std::vector<std::unique_ptr<text::FontFace>> fonts_;
  text::GlyphCache glyphs_;
  std::map<std::uint32_t, std::unique_ptr<Binding>> bindings_;
  std::uint64_t layouts_ = 0;
  std::uint64_t glyphLookups_ = 0;
};
}
