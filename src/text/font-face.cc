#include "text/font-face.hxx"

#include "text/font-errors.hxx"

#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <freetype/freetype.h>
#include <freetype/fttypes.h>
#include <harfbuzz/hb.h>
#include <limits>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <utility>

namespace nacar::text
{
namespace
{
constexpr auto MAX_DATA_BYTES =
    std::uint64_t{std::numeric_limits<std::int32_t>::max()};
constexpr double SCALE_PER_PIXEL = 64.0;
constexpr double MAX_FONT_SIZE_PX = 4096.0;

struct HarfBuzzBlobDeleter
{
  void operator()(hb_blob_t* blob) const noexcept { hb_blob_destroy(blob); }
};

const char* asChars(std::span<const std::byte> bytes)
{
  return std::bit_cast<const char*>(bytes.data());
}

const FT_Byte* asFtBytes(std::span<const std::byte> bytes)
{
  return std::bit_cast<const FT_Byte*>(bytes.data());
}
}

void FreeTypeLibraryDeleter::operator()(FT_Library library) const noexcept
{
  FT_Done_FreeType(library);
}

void FreeTypeFaceDeleter::operator()(FT_Face face) const noexcept
{
  FT_Done_Face(face);
}

void HarfBuzzFontDeleter::operator()(hb_font_t* font) const noexcept
{
  hb_font_destroy(font);
}

Result<FontFace> FontFace::load(std::span<const std::byte> bytes,
                                std::uint32_t faceIndex)
{
  if (bytes.empty()) {
    return fail(font_errors::EMPTY_DATA);
  }
  if (static_cast<std::uint64_t>(bytes.size()) > MAX_DATA_BYTES) {
    return fail(font_errors::DATA_TOO_LARGE);
  }

  const auto blob = std::unique_ptr<hb_blob_t, HarfBuzzBlobDeleter>(
      hb_blob_create(asChars(bytes), static_cast<unsigned int>(bytes.size()),
                     HB_MEMORY_MODE_READONLY, nullptr, nullptr));
  const auto faces = hb_face_count(blob.get());
  if (faces == 0) {
    return fail(font_errors::NOT_A_FONT);
  }
  if (faceIndex >= faces) {
    return fail(font_errors::FACE_INDEX_OUT_OF_RANGE);
  }

  FT_Library library = nullptr;
  if (FT_Init_FreeType(&library) != 0) {
    return fail(font_errors::LIBRARY_INIT_FAILED);
  }
  auto libraryHandle = FreeTypeLibraryHandle(library);

  FT_Face face = nullptr;
  if (FT_New_Memory_Face(library, asFtBytes(bytes),
                         static_cast<FT_Long>(bytes.size()),
                         static_cast<FT_Long>(faceIndex), &face) != 0) {
    return fail(font_errors::NOT_A_FONT);
  }
  auto faceHandle = FreeTypeFaceHandle(face);

  auto hbFace = hb_face_create(blob.get(), faceIndex);
  auto fontHandle = HarfBuzzFontHandle(hb_font_create(hbFace));
  hb_face_destroy(hbFace);

  return FontFace{FontHandles{.library = std::move(libraryHandle),
                              .face = std::move(faceHandle),
                              .font = std::move(fontHandle)}};
}

FontFace::FontFace(FontHandles handles) noexcept : handles_(std::move(handles))
{
}

FontFace::FontFace(FontFace&& other) noexcept
    : handles_(std::move(other.handles_))
{
}

FontFace& FontFace::operator=(FontFace&& other) noexcept
{
  if (this != &other) {
    handles_.font.reset();
    handles_.face.reset();
    handles_.library.reset();
    handles_ = std::move(other.handles_);
  }
  return *this;
}

FontFace::~FontFace() = default;

FontMetrics FontFace::metrics() const
{
  const auto* face = handles_.face.get();
  return FontMetrics{.unitsPerEm = face->units_per_EM,
                     .ascender = face->ascender,
                     .descender = face->descender,
                     .lineGap =
                         face->height - (face->ascender - face->descender),
                     .glyphCount =
                         static_cast<std::uint32_t>(face->num_glyphs)};
}

hb_font_t* FontFace::harfBuzzFont() const noexcept
{
  return handles_.font.get();
}

FT_Face FontFace::freeTypeFace() const noexcept
{
  return handles_.face.get();
}

Result<std::int32_t> fontScaleFromPixels(double sizePx)
{
  const auto scaled = sizePx * SCALE_PER_PIXEL;
  if (!std::isfinite(scaled) || scaled < 1.0 ||
      scaled > MAX_FONT_SIZE_PX * SCALE_PER_PIXEL) {
    return fail(font_errors::INVALID_SIZE);
  }
  return static_cast<std::int32_t>(std::lround(scaled));
}
}
