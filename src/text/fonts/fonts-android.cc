#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-drawable.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/font-ranking.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <android/font.h>
#include <android/system_fonts.h>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::text::fonts
{
namespace
{
inline constexpr std::string_view DEFAULT_SANS_FAMILY = "roboto";

struct IteratorDeleter
{
  void operator()(ASystemFontIterator* iterator) const
  {
    ASystemFontIterator_close(iterator);
  }
};

struct FontDeleter
{
  void operator()(AFont* font) const { AFont_close(font); }
};

using IteratorHandle = std::unique_ptr<ASystemFontIterator, IteratorDeleter>;
using FontHandle = std::unique_ptr<AFont, FontDeleter>;

std::string textOf(const char* value)
{
  return value == nullptr ? std::string{} : std::string{value};
}

SystemFace faceOf(const AFont* font)
{
  auto face = SystemFace{};
  face.path = textOf(AFont_getFontFilePath(font));
  face.faceIndex = static_cast<std::uint32_t>(AFont_getCollectionIndex(font));
  face.weight = AFont_getWeight(font);
  face.italic = AFont_isItalic(font);
  face.locale = textOf(AFont_getLocale(font));
  setAxes(face, AFont_getAxisCount(font), [font](std::size_t index) {
    const auto axis = static_cast<std::uint32_t>(index);
    return FontAxisValue{.tag = AFont_getAxisTag(font, axis),
                         .value = AFont_getAxisValue(font, axis)};
  });
  return face;
}

class SystemFontBackend final : public FontBackend
{
public:
  Result<void> open() override
  {
    auto iterator = IteratorHandle{ASystemFontIterator_open()};
    if (!iterator) {
      return fail(text_errors::BACKEND_UNAVAILABLE,
                  "ASystemFontIterator_open returned null");
    }
    faces_.clear();
    familiesRead_ = false;
    while (auto font = FontHandle{ASystemFontIterator_next(iterator.get())}) {
      if (AFont_getFontFilePath(font.get()) != nullptr) {
        faces_.push_back(faceOf(font.get()));
      }
    }
    if (faces_.empty()) {
      return fail(text_errors::BACKEND_UNAVAILABLE,
                  "ASystemFontIterator listed no font files");
    }
    return {};
  }

  Result<void> systemUiFont(const FontQuery& query, FontFile& out) override
  {
    if (auto ready = ensureFamilies(); !ready) {
      return tl::unexpected{ready.error()};
    }
    const auto italic = query.slant != Slant::upright;
    auto index = bestFace(faces_, FaceWish{.family = DEFAULT_SANS_FAMILY,
                                           .locale = query.locale,
                                           .weight = query.weight,
                                           .italic = italic});
    if (index == NO_FACE) {
      index = bestFace(faces_, FaceWish{.family = {},
                                        .locale = query.locale,
                                        .weight = query.weight,
                                        .italic = italic});
    }
    if (index == NO_FACE) {
      return fail(text_errors::NO_MATCH, "no system font file is listed");
    }
    return fontFileOf(faces_[index], out);
  }

  Result<void> findFont(const FontQuery& query, FontFile& out) override
  {
    const auto key = familyKeyOfName(query.family);
    if (key.empty()) {
      return fail(text_errors::NO_MATCH, "the family name has no letters");
    }
    if (auto ready = ensureFamilies(); !ready) {
      return tl::unexpected{ready.error()};
    }
    const auto index =
        bestFace(faces_, FaceWish{.family = key,
                                  .locale = query.locale,
                                  .weight = query.weight,
                                  .italic = query.slant != Slant::upright});
    if (index == NO_FACE) {
      return fail(text_errors::NO_MATCH, "no system font file matches");
    }
    return fontFileOf(faces_[index], out);
  }

  Result<void> fallbackFonts(const FallbackQuery& query,
                             std::vector<FontFile>& out) override
  {
    out.clear();
    if (auto ready = ensureFamilies(); !ready) {
      return tl::unexpected{ready.error()};
    }
    const auto order =
        fallbackOrder(FallbackOrderSpec{.faces = faces_,
                                        .primaryFamily = query.primaryFamily,
                                        .locale = query.locale});
    auto listed = std::vector<std::size_t>{};
    for (const auto codePoint : query.codePoints) {
      if (listed.size() == MAX_FALLBACK_CANDIDATES) {
        break;
      }
      auto covered = false;
      for (const auto index : listed) {
        const auto has = coversPoint(index, codePoint);
        if (!has) {
          return tl::unexpected{has.error()};
        }
        if (*has) {
          covered = true;
          break;
        }
      }
      if (covered) {
        continue;
      }
      for (const auto index : order) {
        const auto has = coversPoint(index, codePoint);
        if (!has) {
          return tl::unexpected{has.error()};
        }
        if (*has) {
          auto candidate = FontFile{};
          if (auto found = fontFileOf(faces_[index], candidate); !found) {
            return found;
          }
          listed.push_back(index);
          out.push_back(std::move(candidate));
          break;
        }
      }
    }
    return {};
  }

private:
  Result<void> ensureFamilies()
  {
    if (familiesRead_) {
      return {};
    }
    using FaceKey = std::pair<std::string, std::uint32_t>;
    auto listedInfo =
        std::map<FaceKey, std::optional<FaceDrawability::FaceInfo>>{};
    auto faceCounts = std::map<std::string, std::uint32_t>{};
    auto readable = std::vector<SystemFace>{};
    for (const auto& listed : faces_) {
      const auto key = FaceKey{listed.path, listed.faceIndex};
      if (!listedInfo.contains(key)) {
        auto info = drawability_.faceInfo(listed.path, listed.faceIndex);
        if (!info && !is(info.error(), text_errors::FAMILY_UNREADABLE)) {
          return tl::unexpected{info.error()};
        }
        listedInfo.emplace(key, info ? std::optional{std::move(*info)}
                                     : std::nullopt);
      }
      if (const auto& info = listedInfo.at(key); info) {
        faceCounts.try_emplace(listed.path, info->faceCount);
        auto face = listed;
        face.family = familyKeyOfName(info->familyName);
        readable.push_back(std::move(face));
      }
    }
    for (const auto& [path, count] : faceCounts) {
      for (auto index = std::uint32_t{0}; index < count; ++index) {
        if (listedInfo.contains(FaceKey{path, index})) {
          continue;
        }
        auto info = drawability_.faceInfo(path, index);
        if (!info && !is(info.error(), text_errors::FAMILY_UNREADABLE)) {
          return tl::unexpected{info.error()};
        }
        if (info) {
          readable.push_back(SystemFace{
              .path = path,
              .family = familyKeyOfName(info->familyName),
              .locale = {},
              .weight = info->weight,
              .italic = info->italic,
              .faceIndex = index,
          });
        }
      }
    }
    faces_ = std::move(readable);
    familiesRead_ = true;
    return {};
  }

  Result<bool> coversPoint(std::size_t index, char32_t codePoint)
  {
    return drawability_.covers(faces_[index].path, faces_[index].faceIndex,
                               codePoint);
  }

  std::vector<SystemFace> faces_{};
  bool familiesRead_ = false;
  FaceDrawability drawability_;
};
}

std::unique_ptr<FontBackend> openPlatformBackend()
{
  return std::make_unique<SystemFontBackend>();
}
}
