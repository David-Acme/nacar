#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/font-ranking.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <android/font.h>
#include <android/system_fonts.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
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
  face.family = familyKeyOfPath(face.path);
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
    for (const auto index :
         fallbackOrder(FallbackOrderSpec{.faces = faces_,
                                         .primaryFamily = query.primaryFamily,
                                         .locale = query.locale})) {
      auto candidate = FontFile{};
      if (auto found = fontFileOf(faces_[index], candidate); !found) {
        return found;
      }
      out.push_back(std::move(candidate));
    }
    return {};
  }

private:
  std::vector<SystemFace> faces_{};
};
}

std::unique_ptr<FontBackend> openPlatformBackend()
{
  return std::make_unique<SystemFontBackend>();
}
}
