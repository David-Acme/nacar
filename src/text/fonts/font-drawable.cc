#include "text/fonts/font-drawable.hxx"

#include "text/fonts/font-file-faces.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <algorithm>
#include <cstdint>
#include <freetype/freetype.h>
#include <freetype/ftimage.h>
#include <freetype/fttypes.h>
#include <freetype/tttables.h>
#include <map>
#include <nacar/base/error/result.hxx>
#include <string>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::text::fonts
{
namespace
{
std::uint16_t weightOf(FT_Face face)
{
  const auto* os2 =
      static_cast<const TT_OS2*>(FT_Get_Sfnt_Table(face, FT_SFNT_OS2));
  if (os2 == nullptr || os2->usWeightClass == 0) {
    return REGULAR_WEIGHT;
  }
  return os2->usWeightClass;
}

bool italicOf(FT_Face face)
{
  const auto flags = static_cast<FT_ULong>(face->style_flags);
  return (flags & static_cast<FT_ULong>(FT_STYLE_FLAG_ITALIC)) != 0;
}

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

Result<FaceDrawability::FaceInfo>
FaceDrawability::faceInfo(const std::string& path, std::uint32_t faceIndex)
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
  auto info = FaceInfo{
      .familyName = name != nullptr ? std::string{name} : std::string{},
      .weight = weightOf(face),
      .italic = italicOf(face),
      .faceCount = static_cast<std::uint32_t>(face->num_faces),
  };
  FT_Done_Face(face);
  return info;
}

Result<std::vector<FaceDrawability::CodePointRange>>
FaceDrawability::coverageOf(const std::string& path, std::uint32_t faceIndex)
{
  auto ranges = std::vector<CodePointRange>{};
  if (auto ready = ensureLibrary(); !ready) {
    return tl::unexpected{ready.error()};
  }
  auto face = FT_Face{nullptr};
  if (FT_New_Face(library_, path.c_str(), static_cast<FT_Long>(faceIndex),
                  &face) != 0) {
    return ranges;
  }
  if (FT_Select_Charmap(face, FT_ENCODING_UNICODE) == 0) {
    auto glyph = FT_UInt{0};
    auto code = FT_Get_First_Char(face, &glyph);
    while (glyph != 0 && code <= static_cast<FT_ULong>(MAX_CODE_POINT)) {
      const auto point = static_cast<char32_t>(code);
      if (!ranges.empty() && ranges.back().last + 1 == point) {
        ranges.back().last = point;
      }
      else {
        ranges.push_back(CodePointRange{.first = point, .last = point});
      }
      code = FT_Get_Next_Char(face, code, &glyph);
    }
  }
  FT_Done_Face(face);
  return ranges;
}

Result<bool> FaceDrawability::covers(const std::string& path,
                                     std::uint32_t faceIndex,
                                     char32_t codePoint)
{
  const auto key = std::make_pair(path, faceIndex);
  if (!coverage_.contains(key)) {
    auto ranges = coverageOf(path, faceIndex);
    if (!ranges) {
      return tl::unexpected{ranges.error()};
    }
    coverage_.emplace(key, std::move(*ranges));
  }
  const auto& ranges = coverage_.at(key);
  const auto after =
      std::ranges::lower_bound(ranges, codePoint, {}, &CodePointRange::last);
  return after != ranges.end() && after->first <= codePoint;
}
}
