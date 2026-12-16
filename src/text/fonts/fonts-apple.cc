#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/font-ranking.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CTFont.h>
#include <CoreText/CTFontCollection.h>
#include <CoreText/CTFontDescriptor.h>
#include <CoreText/CTFontManager.h>
#include <CoreText/CTFontTraits.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/utf8.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace nacar::text::fonts
{
namespace
{
struct WeightStop
{
  double trait = 0.0;
  std::uint16_t weight = REGULAR_WEIGHT;
};

inline constexpr std::array<WeightStop, 9> WEIGHT_STOPS{{
    {-0.8, 100},
    {-0.6, 200},
    {-0.4, 300},
    {0.0, 400},
    {0.23, 500},
    {0.3, 600},
    {0.4, 700},
    {0.56, 800},
    {0.62, 900},
}};

struct CfDeleter
{
  void operator()(const void* object) const { CFRelease(object); }
};

template <typename Ref>
using CfOwned = std::unique_ptr<std::remove_pointer_t<Ref>, CfDeleter>;

struct FaceLocation
{
  CFURLRef url = nullptr;
  std::string path{};
  std::string name{};
};

std::uint16_t weightOf(double trait)
{
  auto nearest = WEIGHT_STOPS.front();
  for (const auto& stop : WEIGHT_STOPS) {
    if (std::fabs(stop.trait - trait) < std::fabs(nearest.trait - trait)) {
      nearest = stop;
    }
  }
  return nearest.weight;
}

std::string textOf(CFTypeRef value)
{
  if (value == nullptr || CFGetTypeID(value) != CFStringGetTypeID()) {
    return {};
  }
  const auto text = static_cast<CFStringRef>(value);
  const auto capacity =
      CFStringGetMaximumSizeForEncoding(CFStringGetLength(text),
                                        kCFStringEncodingUTF8) +
      1;
  auto buffer = std::vector<char>(static_cast<std::size_t>(capacity));
  if (!CFStringGetCString(text, buffer.data(), capacity,
                          kCFStringEncodingUTF8)) {
    return {};
  }
  return std::string{buffer.data()};
}

CfOwned<CFStringRef> stringOf(std::string_view text)
{
  return CfOwned<CFStringRef>{
      CFStringCreateWithBytes(kCFAllocatorDefault,
                              reinterpret_cast<const UInt8*>(text.data()),
                              static_cast<CFIndex>(text.size()),
                              kCFStringEncodingUTF8, false)};
}

CfOwned<CTFontRef> familyBase(std::string_view family)
{
  if (family.empty()) {
    return CfOwned<CTFontRef>{
        CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 0.0, nullptr)};
  }
  const auto name = stringOf(family);
  if (!name) {
    return CfOwned<CTFontRef>{nullptr};
  }
  auto keys = std::array<const void*, 1>{kCTFontFamilyNameAttribute};
  auto values = std::array<const void*, 1>{name.get()};
  const auto attributes = CfOwned<CFDictionaryRef>{
      CFDictionaryCreate(kCFAllocatorDefault, keys.data(), values.data(), 1,
                         &kCFTypeDictionaryKeyCallBacks,
                         &kCFTypeDictionaryValueCallBacks)};
  if (!attributes) {
    return CfOwned<CTFontRef>{nullptr};
  }
  const auto descriptor = CfOwned<CTFontDescriptorRef>{
      CTFontDescriptorCreateWithAttributes(attributes.get())};
  if (!descriptor) {
    return CfOwned<CTFontRef>{nullptr};
  }
  return CfOwned<CTFontRef>{
      CTFontCreateWithFontDescriptor(descriptor.get(), 0.0, nullptr)};
}

CfOwned<CFTypeRef> copyAttribute(CTFontDescriptorRef descriptor,
                                 CFStringRef key)
{
  return CfOwned<CFTypeRef>{CTFontDescriptorCopyAttribute(descriptor, key)};
}

std::string pathOf(CFURLRef url)
{
  const auto path =
      CfOwned<CFStringRef>{CFURLCopyFileSystemPath(url, kCFURLPOSIXPathStyle)};
  return textOf(path.get());
}

std::vector<std::string> namesInFile(CFURLRef url)
{
  auto names = std::vector<std::string>{};
  const auto descriptors =
      CfOwned<CFArrayRef>{CTFontManagerCreateFontDescriptorsFromURL(url)};
  if (!descriptors) {
    return names;
  }
  const auto count = CFArrayGetCount(descriptors.get());
  for (auto index = CFIndex{0}; index < count; ++index) {
    const auto descriptor = static_cast<CTFontDescriptorRef>(
        CFArrayGetValueAtIndex(descriptors.get(), index));
    names.push_back(
        textOf(copyAttribute(descriptor, kCTFontNameAttribute).get()));
  }
  return names;
}

CFNumberRef numberTrait(CFTypeRef traits, CFStringRef key)
{
  if (traits == nullptr || CFGetTypeID(traits) != CFDictionaryGetTypeID()) {
    return nullptr;
  }
  const auto value =
      CFDictionaryGetValue(static_cast<CFDictionaryRef>(traits), key);
  if (value == nullptr || CFGetTypeID(value) != CFNumberGetTypeID()) {
    return nullptr;
  }
  return static_cast<CFNumberRef>(value);
}

std::uint16_t weightOfTraits(CFTypeRef traits)
{
  const auto number = numberTrait(traits, kCTFontWeightTrait);
  auto trait = double{0.0};
  if (number == nullptr ||
      !CFNumberGetValue(number, kCFNumberFloat64Type, &trait)) {
    return REGULAR_WEIGHT;
  }
  return weightOf(trait);
}

bool italicOfTraits(CFTypeRef traits)
{
  const auto number = numberTrait(traits, kCTFontSymbolicTrait);
  auto symbolic = std::int32_t{0};
  if (number == nullptr ||
      !CFNumberGetValue(number, kCFNumberSInt32Type, &symbolic)) {
    return false;
  }
  return (static_cast<std::uint32_t>(symbolic) &
          static_cast<std::uint32_t>(kCTFontTraitItalic)) != 0;
}

std::string firstLanguageOf(CFTypeRef languages)
{
  if (languages == nullptr || CFGetTypeID(languages) != CFArrayGetTypeID()) {
    return {};
  }
  const auto list = static_cast<CFArrayRef>(languages);
  if (CFArrayGetCount(list) == 0) {
    return {};
  }
  return textOf(CFArrayGetValueAtIndex(list, 0));
}

bool listed(const std::vector<FontFile>& files, const FontFile& file)
{
  return std::any_of(files.begin(), files.end(),
                     [&file](const FontFile& entry) {
                       return entry.path == file.path &&
                              entry.faceIndex == file.faceIndex;
                     });
}

FontFile fileOfFace(const SystemFace& face)
{
  return FontFile{.path = face.path, .faceIndex = face.faceIndex};
}

class SystemFontBackend final : public FontBackend
{
public:
  Result<void> open() override
  {
    faces_.clear();
    namesByFile_.clear();
    const auto collection = CfOwned<CTFontCollectionRef>{
        CTFontCollectionCreateFromAvailableFonts(nullptr)};
    if (!collection) {
      return fail(text_errors::BACKEND_UNAVAILABLE,
                  "CTFontCollectionCreateFromAvailableFonts returned null");
    }
    const auto descriptors = CfOwned<CFArrayRef>{
        CTFontCollectionCreateMatchingFontDescriptors(collection.get())};
    if (!descriptors) {
      return fail(
          text_errors::BACKEND_UNAVAILABLE,
          "CTFontCollectionCreateMatchingFontDescriptors returned null");
    }
    const auto count = CFArrayGetCount(descriptors.get());
    for (auto index = CFIndex{0}; index < count; ++index) {
      const auto descriptor = static_cast<CTFontDescriptorRef>(
          CFArrayGetValueAtIndex(descriptors.get(), index));
      if (auto face = faceOf(descriptor)) {
        faces_.push_back(*face);
      }
    }
    if (faces_.empty()) {
      return fail(text_errors::BACKEND_UNAVAILABLE,
                  "the Core Text collection lists no font file");
    }
    return {};
  }

  Result<void> systemUiFont(const FontQuery& query, FontFile& out) override
  {
    const auto font = CfOwned<CTFontRef>{
        CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 0.0, nullptr)};
    if (!font) {
      return fail(text_errors::LOOKUP_FAILED,
                  "CTFontCreateUIFontForLanguage returned null");
    }
    const auto family = CfOwned<CFStringRef>{CTFontCopyFamilyName(font.get())};
    const auto key = familyKeyOfName(textOf(family.get()));
    const auto index =
        key.empty()
            ? NO_FACE
            : bestFace(faces_,
                       FaceWish{.family = key,
                                .locale = query.locale,
                                .weight = query.weight,
                                .italic = query.slant != Slant::upright});
    if (index != NO_FACE) {
      out = fileOfFace(faces_[index]);
      return {};
    }
    const auto file = fileOfFont(font.get());
    if (!file) {
      return fail(text_errors::LOOKUP_FAILED, "the system UI font has no file");
    }
    out = *file;
    return {};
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
      return fail(text_errors::NO_MATCH, "no installed face has the family");
    }
    out = fileOfFace(faces_[index]);
    return {};
  }

  Result<void> fallbackFonts(const FallbackQuery& query,
                             std::vector<FontFile>& out) override
  {
    out.clear();
    if (!isValidUtf8(query.primaryFamily)) {
      return fail(text_errors::INVALID_QUERY,
                  "the primary family must be UTF-8");
    }
    const auto base = familyBase(query.primaryFamily);
    if (!base) {
      return fail(text_errors::LOOKUP_FAILED, "no base font for the fallback");
    }
    for (const auto codePoint : query.codePoints) {
      auto text = std::string{};
      if (!appendUtf8(text, codePoint)) {
        continue;
      }
      const auto encoded = stringOf(text);
      if (!encoded) {
        return fail(text_errors::LOOKUP_FAILED,
                    "CFStringCreateWithBytes returned null");
      }
      const auto font = CfOwned<CTFontRef>{
          CTFontCreateForString(base.get(), encoded.get(),
                                CFRangeMake(0,
                                            CFStringGetLength(encoded.get())))};
      if (!font) {
        continue;
      }
      const auto coverage =
          CfOwned<CFCharacterSetRef>{CTFontCopyCharacterSet(font.get())};
      if (!coverage ||
          !CFCharacterSetIsLongCharacterMember(coverage.get(),
                                               static_cast<UTF32Char>(
                                                   codePoint))) {
        continue;
      }
      const auto file = fileOfFont(font.get());
      if (file && !listed(out, *file)) {
        out.push_back(*file);
      }
    }
    return {};
  }

private:
  std::optional<SystemFace> faceOf(CTFontDescriptorRef descriptor)
  {
    const auto url = copyAttribute(descriptor, kCTFontURLAttribute);
    const auto name = copyAttribute(descriptor, kCTFontNameAttribute);
    const auto file = fileFor(url.get(), name.get());
    if (!file) {
      return std::nullopt;
    }
    const auto family = copyAttribute(descriptor, kCTFontFamilyNameAttribute);
    const auto languages = copyAttribute(descriptor, kCTFontLanguagesAttribute);
    const auto traits = copyAttribute(descriptor, kCTFontTraitsAttribute);
    auto face = SystemFace{};
    face.path = file->path;
    face.faceIndex = file->faceIndex;
    face.family = familyKeyOfName(textOf(family.get()));
    face.locale = firstLanguageOf(languages.get());
    face.weight = weightOfTraits(traits.get());
    face.italic = italicOfTraits(traits.get());
    return face;
  }

  std::optional<FontFile> fileOfFont(CTFontRef font)
  {
    const auto url =
        CfOwned<CFTypeRef>{CTFontCopyAttribute(font, kCTFontURLAttribute)};
    const auto name = CfOwned<CFStringRef>{CTFontCopyPostScriptName(font)};
    return fileFor(url.get(), name.get());
  }

  std::optional<FontFile> fileFor(CFTypeRef url, CFTypeRef name)
  {
    if (url == nullptr || CFGetTypeID(url) != CFURLGetTypeID()) {
      return std::nullopt;
    }
    auto location = FaceLocation{};
    location.url = static_cast<CFURLRef>(url);
    location.path = pathOf(location.url);
    location.name = textOf(name);
    if (location.path.empty()) {
      return std::nullopt;
    }
    const auto index = faceIndexOf(location);
    if (!index) {
      return std::nullopt;
    }
    return FontFile{.path = location.path, .faceIndex = *index};
  }

  std::optional<std::uint32_t> faceIndexOf(const FaceLocation& location)
  {
    auto cached = namesByFile_.find(location.path);
    if (cached == namesByFile_.end()) {
      cached =
          namesByFile_.emplace(location.path, namesInFile(location.url)).first;
    }
    const auto& names = cached->second;
    for (auto index = std::size_t{0}; index < names.size(); ++index) {
      if (names[index] == location.name) {
        return static_cast<std::uint32_t>(index);
      }
    }
    return std::nullopt;
  }

  std::vector<SystemFace> faces_{};
  std::map<std::string, std::vector<std::string>> namesByFile_{};
};
}

std::unique_ptr<FontBackend> openPlatformBackend()
{
  return std::make_unique<SystemFontBackend>();
}
}
