#include "text/fonts/font-drawable.hxx"

#include "text/fonts/font-file-faces.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <cstdint>
#include <freetype/freetype.h>
#include <freetype/ftimage.h>
#include <freetype/fttypes.h>
#include <map>
#include <nacar/base/error/result.hxx>
#include <string>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::text::fonts
{
namespace
{
bool hasOutline(FT_Face face)
{
  const auto count = static_cast<FT_UInt>(face->num_glyphs);
  for (auto glyph = FT_UInt{0}; glyph < count; ++glyph) {
    if (FT_Load_Glyph(face, glyph,
                      FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING |
                          FT_LOAD_NO_BITMAP) == 0 &&
        face->glyph->outline.n_points > 0) {
      return true;
    }
  }
  return false;
}

bool hasBitmap(FT_Face face)
{
  const auto count = static_cast<FT_UInt>(face->num_glyphs);
  if (face->num_fixed_sizes <= 0 || FT_Select_Size(face, 0) != 0) {
    return false;
  }
  for (auto glyph = FT_UInt{0}; glyph < count; ++glyph) {
    if (FT_Load_Glyph(face, glyph, FT_LOAD_DEFAULT) == 0 &&
        face->glyph->format == FT_GLYPH_FORMAT_BITMAP &&
        face->glyph->bitmap.width > 0 && face->glyph->bitmap.rows > 0) {
      return true;
    }
  }
  return false;
}
}

FaceDrawability::~FaceDrawability()
{
  if (library_ != nullptr) {
    FT_Done_FreeType(library_);
  }
}

Result<void> FaceDrawability::ensureLibrary()
{
  if (library_ != nullptr) {
    return {};
  }
  if (FT_Init_FreeType(&library_) != 0) {
    library_ = nullptr;
    return fail(text_errors::LIBRARY_INIT_FAILED);
  }
  return {};
}

Result<bool> FaceDrawability::drawable(const std::string& path,
                                       std::uint32_t faceIndex)
{
  const auto key = std::make_pair(path, faceIndex);
  if (const auto cached = cache_.find(key); cached != cache_.end()) {
    return cached->second;
  }
  const auto faces = readFontFileFaces(path);
  if (!faces) {
    return tl::unexpected{faces.error()};
  }
  if (faceIndex >= faces->size()) {
    cache_.emplace(key, false);
    return false;
  }
  if (auto ready = ensureLibrary(); !ready) {
    return tl::unexpected{ready.error()};
  }
  auto face = FT_Face{nullptr};
  if (FT_New_Face(library_, path.c_str(), static_cast<FT_Long>(faceIndex),
                  &face) != 0) {
    cache_.emplace(key, false);
    return false;
  }
  const auto usable = hasOutline(face) || hasBitmap(face);
  FT_Done_Face(face);
  cache_.emplace(key, usable);
  return usable;
}

Result<std::string> FaceDrawability::familyName(const std::string& path,
                                                std::uint32_t faceIndex)
{
  if (auto ready = ensureLibrary(); !ready) {
    return tl::unexpected{ready.error()};
  }
  auto face = FT_Face{nullptr};
  if (FT_New_Face(library_, path.c_str(), static_cast<FT_Long>(faceIndex),
                  &face) != 0) {
    return fail(text_errors::FAMILY_UNREADABLE);
  }
  const auto* name = face->family_name;
  auto family = name != nullptr ? std::string{name} : std::string{};
  FT_Done_Face(face);
  return family;
}
}
