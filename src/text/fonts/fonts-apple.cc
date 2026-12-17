#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-drawable.hxx"
#include "text/fonts/font-file-faces.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/font-ranking.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreText/CTFont.h>
#include <CoreText/CTFontDescriptor.h>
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
#include <utility>
#include <vector>

namespace nacar::text::fonts
{
namespace
{
inline constexpr std::size_t SINGLE_FACE = 1;
inline constexpr std::uint32_t FIRST_FACE = 0;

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

struct CodePointSpec
{
  CTFontRef base;
  CFStringRef text;
  char32_t codePoint;
  std::string_view locale;
};

struct FaceFacts
{
  std::string locale;
  CfOwned<CFCharacterSetRef> coverage;
  std::string family;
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

CfOwned<CFArrayRef> matchingDescriptors(CFStringRef key, CFTypeRef value)
{
  auto keys = std::array<const void*, 1>{key};
  auto values = std::array<const void*, 1>{value};
  const auto attributes = CfOwned<CFDictionaryRef>{
      CFDictionaryCreate(kCFAllocatorDefault, keys.data(), values.data(), 1,
                         &kCFTypeDictionaryKeyCallBacks,
                         &kCFTypeDictionaryValueCallBacks)};
  if (!attributes) {
    return CfOwned<CFArrayRef>{nullptr};
  }
  const auto descriptor = CfOwned<CTFontDescriptorRef>{
      CTFontDescriptorCreateWithAttributes(attributes.get())};
  if (!descriptor) {
    return CfOwned<CFArrayRef>{nullptr};
  }
  const auto mandatory = CfOwned<CFSetRef>{
      CFSetCreate(kCFAllocatorDefault, keys.data(), 1, &kCFTypeSetCallBacks)};
  if (!mandatory) {
    return CfOwned<CFArrayRef>{nullptr};
  }
  return CfOwned<CFArrayRef>{
      CTFontDescriptorCreateMatchingFontDescriptors(descriptor.get(),
                                                    mandatory.get())};
}

CfOwned<CFTypeRef> copyAttribute(CTFontDescriptorRef descriptor,
                                 CFStringRef key)
{
  return CfOwned<CFTypeRef>{CTFontDescriptorCopyAttribute(descriptor, key)};
}

std::string pathOf(CFTypeRef url)
{
  if (url == nullptr || CFGetTypeID(url) != CFURLGetTypeID()) {
    return {};
  }
  const auto path =
      CfOwned<CFStringRef>{CFURLCopyFileSystemPath(static_cast<CFURLRef>(url),
                                                   kCFURLPOSIXPathStyle)};
  return textOf(path.get());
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

bool covers(CFCharacterSetRef coverage, char32_t codePoint)
{
  return coverage != nullptr &&
         CFCharacterSetIsLongCharacterMember(coverage,
                                             static_cast<UTF32Char>(codePoint));
}

bool covers(CTFontRef font, char32_t codePoint)
{
  const auto coverage =
      CfOwned<CFCharacterSetRef>{CTFontCopyCharacterSet(font)};
  return covers(coverage.get(), codePoint);
}

bool listed(const std::vector<FontFile>& files, const FontFile& file)
{
  return std::any_of(files.begin(), files.end(),
                     [&file](const FontFile& entry) {
                       return entry.path == file.path &&
                              entry.faceIndex == file.faceIndex;
                     });
}

bool hasName(const std::vector<std::string>& names, const std::string& name)
{
  return std::ranges::find(names, name) != names.end();
}

bool precedesFile(const SystemFace& left, const SystemFace& right)
{
  if (left.path != right.path) {
    return left.path < right.path;
  }
  return left.faceIndex < right.faceIndex;
}

FontFile fileOfFace(const SystemFace& face)
{
  return FontFile{.path = face.path, .faceIndex = face.faceIndex};
}

std::pair<std::string, std::uint32_t> faceKeyOf(const FontFile& file)
{
  return {file.path, file.faceIndex};
}

bool coveredBy(const std::vector<const FaceFacts*>& listedFacts,
               char32_t codePoint)
{
  return std::ranges::any_of(listedFacts, [codePoint](const FaceFacts* facts) {
    return covers(facts->coverage.get(), codePoint);
  });
}

class SystemFontBackend final : public FontBackend
{
public:
  Result<void> open() override
  {
    facesByFile_.clear();
    factsByFace_.clear();
    const auto font = CfOwned<CTFontRef>{
        CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 0.0, nullptr)};
    if (!font) {
      return fail(text_errors::BACKEND_UNAVAILABLE,
                  "CTFontCreateUIFontForLanguage returned null");
    }
    return {};
  }

  Result<void> systemUiFont(const FontQuery&, FontFile& out) override
  {
    const auto font = CfOwned<CTFontRef>{
        CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 0.0, nullptr)};
    if (!font) {
      return fail(text_errors::LOOKUP_FAILED,
                  "CTFontCreateUIFontForLanguage returned null");
    }
    const auto file = fileOfFont(font.get());
    if (!file) {
      return fail(text_errors::LOOKUP_FAILED,
                  "the system UI font has no drawable face in its file");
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
    const auto family = stringOf(query.family);
    if (!family) {
      return fail(text_errors::LOOKUP_FAILED,
                  "CFStringCreateWithBytes returned null");
    }
    const auto descriptors =
        matchingDescriptors(kCTFontFamilyNameAttribute, family.get());
    auto candidates = descriptors ? faceCandidates(descriptors.get(), key)
                                  : std::vector<SystemFace>{};
    std::erase_if(candidates, [&](const SystemFace& face) {
      return familyKeyOfName(
                 factsByFace_.at(faceKeyOf(fileOfFace(face))).family) != key;
    });
    const auto index =
        bestFace(candidates, FaceWish{.family = key,
                                      .locale = query.locale,
                                      .weight = query.weight,
                                      .italic = query.slant != Slant::upright});
    if (index != NO_FACE) {
      out = fileOfFace(candidates[index]);
      return {};
    }
    auto uiFile = FontFile{};
    if (systemUiFont(query, uiFile).has_value() && isFamily(uiFile, key)) {
      out = uiFile;
      return {};
    }
    return fail(text_errors::NO_MATCH,
                "no drawable installed face has the family");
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
    auto listedFacts = std::vector<const FaceFacts*>{};
    for (const auto codePoint : query.codePoints) {
      if (out.size() == MAX_FALLBACK_CANDIDATES) {
        break;
      }
      if (coveredBy(listedFacts, codePoint)) {
        continue;
      }
      auto text = std::string{};
      if (!appendUtf8(text, codePoint)) {
        continue;
      }
      const auto encoded = stringOf(text);
      if (!encoded) {
        return fail(text_errors::LOOKUP_FAILED,
                    "CFStringCreateWithBytes returned null");
      }
      const auto file = fileForCodePoint(CodePointSpec{
          .base = base.get(),
          .text = encoded.get(),
          .codePoint = codePoint,
          .locale = query.locale,
      });
      if (file && !listed(out, *file)) {
        out.push_back(*file);
        listedFacts.push_back(&factsByFace_.at(faceKeyOf(*file)));
      }
    }
    return {};
  }

private:
  std::optional<FontFile> fileForCodePoint(const CodePointSpec& spec)
  {
    const auto font = CfOwned<CTFontRef>{
        CTFontCreateForString(spec.base, spec.text,
                              CFRangeMake(0, CFStringGetLength(spec.text)))};
    if (font && covers(font.get(), spec.codePoint)) {
      if (auto file = fileOfFont(font.get())) {
        factsOf(*file, font.get());
        return file;
      }
    }
    const auto charset =
        CfOwned<CFCharacterSetRef>{CFCharacterSetCreateWithCharactersInRange(
            kCFAllocatorDefault,
            CFRangeMake(static_cast<CFIndex>(spec.codePoint), 1))};
    if (!charset) {
      return std::nullopt;
    }
    const auto descriptors =
        matchingDescriptors(kCTFontCharacterSetAttribute, charset.get());
    if (!descriptors) {
      return std::nullopt;
    }
    auto candidates = faceCandidates(descriptors.get(), std::string_view{});
    std::ranges::sort(candidates, precedesFile);
    const auto best =
        bestFace(candidates, FaceWish{.family = {}, .locale = spec.locale});
    if (best == NO_FACE) {
      return std::nullopt;
    }
    const auto file = fileOfFace(candidates[best]);
    if (!covers(factsByFace_.at(faceKeyOf(file)).coverage.get(),
                spec.codePoint)) {
      return std::nullopt;
    }
    return file;
  }

  std::vector<SystemFace> faceCandidates(CFArrayRef descriptors,
                                         std::string_view family)
  {
    auto faces = std::vector<SystemFace>{};
    const auto count = CFArrayGetCount(descriptors);
    for (auto index = CFIndex{0}; index < count; ++index) {
      const auto descriptor = static_cast<CTFontDescriptorRef>(
          CFArrayGetValueAtIndex(descriptors, index));
      if (auto face = systemFaceOf(descriptor, family)) {
        faces.push_back(*face);
      }
    }
    return faces;
  }

  std::optional<SystemFace> systemFaceOf(CTFontDescriptorRef descriptor,
                                         std::string_view family)
  {
    const auto url = copyAttribute(descriptor, kCTFontURLAttribute);
    const auto name = copyAttribute(descriptor, kCTFontNameAttribute);
    const auto file = fileFor(url.get(), name.get());
    if (!file) {
      return std::nullopt;
    }
    if (!factsByFace_.contains(faceKeyOf(*file))) {
      const auto font = CfOwned<CTFontRef>{
          CTFontCreateWithFontDescriptor(descriptor, 0.0, nullptr)};
      if (!font) {
        return std::nullopt;
      }
      const auto fontUrl = CfOwned<CFTypeRef>{
          CTFontCopyAttribute(font.get(), kCTFontURLAttribute)};
      if (pathOf(fontUrl.get()) != file->path) {
        return std::nullopt;
      }
      factsOf(*file, font.get());
    }
    const auto traits = copyAttribute(descriptor, kCTFontTraitsAttribute);
    auto face = SystemFace{};
    face.path = file->path;
    face.faceIndex = file->faceIndex;
    face.family = std::string{family};
    face.locale = factsByFace_.at(faceKeyOf(*file)).locale;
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
    const auto path = pathOf(url);
    if (path.empty()) {
      return std::nullopt;
    }
    const auto index = faceIndexOf(path, textOf(name));
    if (!index) {
      return std::nullopt;
    }
    return FontFile{.path = path, .faceIndex = *index};
  }

  std::optional<std::uint32_t> faceIndexOf(const std::string& path,
                                           const std::string& name)
  {
    const auto& faces = fontFileFacesOf(path);
    if (faces.size() == SINGLE_FACE) {
      if (drawableFace(path, FIRST_FACE)) {
        return FIRST_FACE;
      }
      return std::nullopt;
    }
    for (auto index = std::size_t{0}; index < faces.size(); ++index) {
      const auto face = static_cast<std::uint32_t>(index);
      if (hasName(faces[index].postScriptNames, name) &&
          drawableFace(path, face)) {
        return face;
      }
    }
    return std::nullopt;
  }

  const std::vector<FontFileFace>& fontFileFacesOf(const std::string& path)
  {
    const auto found = facesByFile_.find(path);
    if (found != facesByFile_.end()) {
      return found->second;
    }
    auto faces = readFontFileFaces(path);
    return facesByFile_
        .emplace(path, faces ? std::move(*faces) : std::vector<FontFileFace>{})
        .first->second;
  }

  bool drawableFace(const std::string& path, std::uint32_t index)
  {
    const auto usable = drawability_.drawable(path, index);
    return usable.has_value() && *usable;
  }

  bool isFamily(const FontFile& file, const std::string& key)
  {
    const auto name = drawability_.familyName(file.path, file.faceIndex);
    return name.has_value() && familyKeyOfName(*name) == key;
  }

  const FaceFacts& factsOf(const FontFile& file, CTFontRef font)
  {
    const auto key = faceKeyOf(file);
    if (const auto found = factsByFace_.find(key);
        found != factsByFace_.end()) {
      return found->second;
    }
    const auto languages =
        CfOwned<CFArrayRef>{CTFontCopySupportedLanguages(font)};
    auto facts = FaceFacts{
        .locale = firstLanguageOf(languages.get()),
        .coverage = CfOwned<CFCharacterSetRef>{CTFontCopyCharacterSet(font)},
        .family = drawability_.familyName(file.path, file.faceIndex)
                      .value_or(std::string{}),
    };
    return factsByFace_.emplace(key, std::move(facts)).first->second;
  }

  FaceDrawability drawability_;
  std::map<std::pair<std::string, std::uint32_t>, FaceFacts> factsByFace_;
  std::map<std::string, std::vector<FontFileFace>> facesByFile_;
};
}

std::unique_ptr<FontBackend> openPlatformBackend()
{
  return std::make_unique<SystemFontBackend>();
}
}
