#pragma once

#include "text/fonts/font-query.hxx"

#include <cstddef>
#include <cstdint>
#include <freetype/freetype.h>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <type_traits>

struct hb_font_t;

namespace nacar::text
{
struct FontMetrics
{
  std::uint16_t unitsPerEm;
  std::int32_t ascender;
  std::int32_t descender;
  std::int32_t lineGap;
  std::uint32_t glyphCount;
};

struct FreeTypeLibraryDeleter
{
  void operator()(FT_Library library) const noexcept;
};

struct FreeTypeFaceDeleter
{
  void operator()(FT_Face face) const noexcept;
};

struct HarfBuzzFontDeleter
{
  void operator()(hb_font_t* font) const noexcept;
};

using FreeTypeLibraryHandle =
    std::unique_ptr<std::remove_pointer_t<FT_Library>, FreeTypeLibraryDeleter>;
using FreeTypeFaceHandle =
    std::unique_ptr<std::remove_pointer_t<FT_Face>, FreeTypeFaceDeleter>;
using HarfBuzzFontHandle = std::unique_ptr<hb_font_t, HarfBuzzFontDeleter>;

struct FontHandles
{
  FreeTypeLibraryHandle library;
  FreeTypeFaceHandle face;
  HarfBuzzFontHandle font;
};

class FontFace
{
public:
  static Result<FontFace> load(std::span<const std::byte> bytes,
                               const fonts::FontFile& file);

  FontFace(FontFace&& other) noexcept;
  FontFace& operator=(FontFace&& other) noexcept;
  FontFace(const FontFace&) = delete;
  FontFace& operator=(const FontFace&) = delete;
  ~FontFace();

  FontMetrics metrics() const;
  hb_font_t* harfBuzzFont() const noexcept;
  FT_Face freeTypeFace() const noexcept;

private:
  explicit FontFace(FontHandles handles) noexcept;

  FontHandles handles_;
};

Result<std::int32_t> fontScaleFromPixels(double sizePx);
}
