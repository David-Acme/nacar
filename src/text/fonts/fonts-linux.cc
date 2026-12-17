#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fontconfig-backend.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <dlfcn.h>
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
inline constexpr std::string_view FONTCONFIG_LIBRARY = "libfontconfig.so.1";
inline constexpr int OPEN_FLAGS = RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE;
inline constexpr int FC_TRUE = 1;
inline constexpr int FC_MATCH_PATTERN = 0;
inline constexpr int FC_RESULT_MATCH = 0;
inline constexpr int FC_SLANT_ROMAN = 0;
inline constexpr int FC_SLANT_ITALIC = 100;
inline constexpr int FC_SLANT_OBLIQUE = 110;
inline constexpr const char* FC_FAMILY = "family";
inline constexpr const char* FC_FILE = "file";
inline constexpr const char* FC_INDEX = "index";
inline constexpr const char* FC_LANG = "lang";
inline constexpr const char* FC_SLANT = "slant";
inline constexpr const char* FC_WEIGHT = "weight";
inline constexpr const char* FC_WIDTH = "width";
inline constexpr const char* FC_CHARSET = "charset";
inline constexpr std::string_view GENERIC_SANS_SERIF = "sans-serif";

struct FcConfig;
struct FcPattern;
struct FcCharSet;

struct FcFontSet
{
  int nfont;
  int sfont;
  FcPattern** fonts;
};

using FcChar8 = unsigned char;
using InitLoadConfigFn = FcConfig* (*)();
using ConfigDestroyFn = void (*)(FcConfig*);
using ConfigSubstituteFn = int (*)(FcConfig*, FcPattern*, int);
using DefaultSubstituteFn = void (*)(FcPattern*);
using SetDefaultSubstituteFn = void (*)(FcConfig*, FcPattern*);
using PatternCreateFn = FcPattern* (*)();
using PatternDestroyFn = void (*)(FcPattern*);
using PatternAddStringFn = int (*)(FcPattern*, const char*, const FcChar8*);
using PatternAddIntegerFn = int (*)(FcPattern*, const char*, int);
using PatternAddCharSetFn = int (*)(FcPattern*, const char*, const FcCharSet*);
using PatternGetStringFn = int (*)(const FcPattern*, const char*, int,
                                   FcChar8**);
using PatternGetIntegerFn = int (*)(const FcPattern*, const char*, int, int*);
using PatternGetCharSetFn = int (*)(const FcPattern*, const char*, int,
                                    FcCharSet**);
using CharSetCreateFn = FcCharSet* (*)();
using CharSetAddCharFn = int (*)(FcCharSet*, std::uint32_t);
using CharSetHasCharFn = int (*)(const FcCharSet*, std::uint32_t);
using CharSetDestroyFn = void (*)(FcCharSet*);
using FontMatchFn = FcPattern* (*)(FcConfig*, FcPattern*, int*);
using FontSortFn = FcFontSet* (*)(FcConfig*, FcPattern*, int, FcCharSet**,
                                  int*);
using FontSetDestroyFn = void (*)(FcFontSet*);
using WeightFromOpenTypeFn = int (*)(int);

struct Api
{
  InitLoadConfigFn initLoadConfigAndFonts = nullptr;
  ConfigDestroyFn configDestroy = nullptr;
  ConfigSubstituteFn configSubstitute = nullptr;
  DefaultSubstituteFn defaultSubstitute = nullptr;
  SetDefaultSubstituteFn configSetDefaultSubstitute = nullptr;
  PatternCreateFn patternCreate = nullptr;
  PatternDestroyFn patternDestroy = nullptr;
  PatternAddStringFn patternAddString = nullptr;
  PatternAddIntegerFn patternAddInteger = nullptr;
  PatternAddCharSetFn patternAddCharSet = nullptr;
  PatternGetStringFn patternGetString = nullptr;
  PatternGetIntegerFn patternGetInteger = nullptr;
  PatternGetCharSetFn patternGetCharSet = nullptr;
  CharSetCreateFn charSetCreate = nullptr;
  CharSetAddCharFn charSetAddChar = nullptr;
  CharSetHasCharFn charSetHasChar = nullptr;
  CharSetDestroyFn charSetDestroy = nullptr;
  FontMatchFn fontMatch = nullptr;
  FontSortFn fontSort = nullptr;
  FontSetDestroyFn fontSetDestroy = nullptr;
  WeightFromOpenTypeFn weightFromOpenType = nullptr;
};

struct PatternDeleter
{
  PatternDestroyFn destroy = nullptr;

  void operator()(FcPattern* pattern) const { destroy(pattern); }
};

struct CharSetDeleter
{
  CharSetDestroyFn destroy = nullptr;

  void operator()(FcCharSet* set) const { destroy(set); }
};

struct FontSetDeleter
{
  FontSetDestroyFn destroy = nullptr;

  void operator()(FcFontSet* set) const { destroy(set); }
};

using PatternHandle = std::unique_ptr<FcPattern, PatternDeleter>;
using CharSetHandle = std::unique_ptr<FcCharSet, CharSetDeleter>;
using FontSetHandle = std::unique_ptr<FcFontSet, FontSetDeleter>;

struct PatternSpec
{
  std::string_view family;
  std::string_view locale;
  std::uint16_t weight;
  Slant slant;
  std::uint16_t stretch;
};

template <typename Fn>
struct SymbolSpec
{
  void* library;
  const char* name;
  Fn& target;
};

template <typename Fn>
Result<void> loadSymbol(SymbolSpec<Fn> spec)
{
  const auto symbol = dlsym(spec.library, spec.name);
  if (symbol == nullptr) {
    return fail(text_errors::BACKEND_UNAVAILABLE,
                std::string{"missing fontconfig symbol "} + spec.name);
  }
  spec.target = std::bit_cast<Fn>(symbol);
  return {};
}

Result<void> loadApi(void* library, Api& api)
{
  auto loaded = Result<void>{};
  const auto load = [&](const char* name, auto& target) {
    if (loaded) {
      loaded = loadSymbol(
          SymbolSpec{.library = library, .name = name, .target = target});
    }
  };
  load("FcInitLoadConfigAndFonts", api.initLoadConfigAndFonts);
  load("FcConfigDestroy", api.configDestroy);
  load("FcConfigSubstitute", api.configSubstitute);
  load("FcDefaultSubstitute", api.defaultSubstitute);
  load("FcPatternCreate", api.patternCreate);
  load("FcPatternDestroy", api.patternDestroy);
  load("FcPatternAddString", api.patternAddString);
  load("FcPatternAddInteger", api.patternAddInteger);
  load("FcPatternAddCharSet", api.patternAddCharSet);
  load("FcPatternGetString", api.patternGetString);
  load("FcPatternGetInteger", api.patternGetInteger);
  load("FcPatternGetCharSet", api.patternGetCharSet);
  load("FcCharSetCreate", api.charSetCreate);
  load("FcCharSetAddChar", api.charSetAddChar);
  load("FcCharSetHasChar", api.charSetHasChar);
  load("FcCharSetDestroy", api.charSetDestroy);
  load("FcFontMatch", api.fontMatch);
  load("FcFontSort", api.fontSort);
  load("FcFontSetDestroy", api.fontSetDestroy);
  load("FcWeightFromOpenType", api.weightFromOpenType);
  api.configSetDefaultSubstitute = std::bit_cast<SetDefaultSubstituteFn>(
      dlsym(library, "FcConfigSetDefaultSubstitute"));
  return loaded;
}

int slantValue(Slant slant)
{
  switch (slant) {
    case Slant::italic:
      return FC_SLANT_ITALIC;
    case Slant::oblique:
      return FC_SLANT_OBLIQUE;
    case Slant::upright:
      break;
  }
  return FC_SLANT_ROMAN;
}

char asciiLower(char value)
{
  return value >= 'A' && value <= 'Z' ? static_cast<char>(value - 'A' + 'a')
                                      : value;
}

bool equalsIgnoreCase(std::string_view left, std::string_view right)
{
  return std::ranges::equal(left, right, [](char a, char b) {
    return asciiLower(a) == asciiLower(b);
  });
}

struct StringAttribute
{
  FcPattern* pattern;
  const char* object;
  std::string_view value;
};

struct IntegerAttribute
{
  FcPattern* pattern;
  const char* object;
  int value;
};

class FontconfigBackend final : public FontBackend
{
public:
  explicit FontconfigBackend(std::string library) : library_{std::move(library)}
  {
  }

  ~FontconfigBackend() override
  {
    if (config_ != nullptr) {
      api_.configDestroy(config_);
    }
    if (handle_ != nullptr) {
      dlclose(handle_);
    }
  }

  FontconfigBackend(const FontconfigBackend&) = delete;
  FontconfigBackend& operator=(const FontconfigBackend&) = delete;
  FontconfigBackend(FontconfigBackend&&) = delete;
  FontconfigBackend& operator=(FontconfigBackend&&) = delete;

  Result<void> open() override
  {
    handle_ = dlopen(library_.c_str(), OPEN_FLAGS);
    if (handle_ == nullptr) {
      const auto* reason = dlerror();
      return fail(text_errors::BACKEND_UNAVAILABLE,
                  "cannot open " + library_ + ": " +
                      (reason != nullptr ? reason : "no reason given"));
    }
    if (auto loaded = loadApi(handle_, api_); !loaded) {
      return loaded;
    }
    config_ = api_.initLoadConfigAndFonts();
    if (config_ == nullptr) {
      return fail(text_errors::BACKEND_UNAVAILABLE,
                  "FcInitLoadConfigAndFonts returned no configuration");
    }
    return {};
  }

  Result<void> systemUiFont(const FontQuery& query, FontFile& out) override
  {
    auto pattern = PatternHandle{};
    const auto spec = PatternSpec{.family = GENERIC_SANS_SERIF,
                                  .locale = query.locale,
                                  .weight = query.weight,
                                  .slant = query.slant,
                                  .stretch = query.stretch};
    if (auto made = makePattern(spec, pattern); !made) {
      return made;
    }
    substitute(pattern.get());
    return matchTo(pattern.get(), out);
  }

  Result<void> findFont(const FontQuery& query, FontFile& out) override
  {
    auto pattern = PatternHandle{};
    const auto spec = PatternSpec{.family = query.family,
                                  .locale = query.locale,
                                  .weight = query.weight,
                                  .slant = query.slant,
                                  .stretch = query.stretch};
    if (auto made = makePattern(spec, pattern); !made) {
      return made;
    }
    substitute(pattern.get());
    auto matched = PatternHandle{};
    if (auto found = matchPattern(pattern.get(), matched); !found) {
      return found;
    }
    if (!hasFamily(matched.get(), query.family)) {
      return fail(text_errors::NO_MATCH,
                  "the best match has a different family name");
    }
    return fileOf(matched.get(), out);
  }

  Result<void> fallbackFonts(const FallbackQuery& query,
                             std::vector<FontFile>& out) override
  {
    auto pattern = PatternHandle{};
    const auto spec = PatternSpec{.family = query.primaryFamily,
                                  .locale = query.locale,
                                  .weight = REGULAR_WEIGHT,
                                  .slant = Slant::upright,
                                  .stretch = REGULAR_STRETCH};
    if (auto made = makePattern(spec, pattern); !made) {
      return made;
    }
    const auto charset = CharSetHandle{api_.charSetCreate(),
                                       CharSetDeleter{api_.charSetDestroy}};
    if (!charset) {
      return fail(text_errors::LOOKUP_FAILED, "FcCharSetCreate returned null");
    }
    for (const auto codePoint : query.codePoints) {
      if (api_.charSetAddChar(charset.get(),
                              static_cast<std::uint32_t>(codePoint)) == 0) {
        return fail(text_errors::LOOKUP_FAILED, "FcCharSetAddChar failed");
      }
    }
    if (api_.patternAddCharSet(pattern.get(), FC_CHARSET, charset.get()) == 0) {
      return fail(text_errors::LOOKUP_FAILED, "FcPatternAddCharSet failed");
    }
    substitute(pattern.get());
    auto result = 0;
    const auto sorted = FontSetHandle{api_.fontSort(config_, pattern.get(),
                                                    FC_TRUE, nullptr, &result),
                                      FontSetDeleter{api_.fontSetDestroy}};
    if (!sorted) {
      return fail(text_errors::LOOKUP_FAILED, "FcFontSort returned no set");
    }
    out.clear();
    auto uncovered =
        std::vector<char32_t>{query.codePoints.begin(), query.codePoints.end()};
    for (auto index = 0; index < sorted->nfont; ++index) {
      auto candidate = FontFile{};
      if (!fileOf(sorted->fonts[index], candidate)) {
        continue;
      }
      const auto duplicate =
          std::ranges::any_of(out, [&candidate](const FontFile& known) {
            return known.path == candidate.path &&
                   known.faceIndex == candidate.faceIndex;
          });
      if (!duplicate && addsCoverage(sorted->fonts[index], uncovered)) {
        out.push_back(std::move(candidate));
      }
    }
    return {};
  }

private:
  Result<void> addString(StringAttribute attribute) const
  {
    const auto text = std::string{attribute.value};
    if (api_.patternAddString(attribute.pattern, attribute.object,
                              std::bit_cast<const FcChar8*>(text.c_str())) ==
        0) {
      return fail(text_errors::LOOKUP_FAILED, "FcPatternAddString failed");
    }
    return {};
  }

  Result<void> addInteger(IntegerAttribute attribute) const
  {
    if (attribute.value < 0 ||
        api_.patternAddInteger(attribute.pattern, attribute.object,
                               attribute.value) == 0) {
      return fail(text_errors::LOOKUP_FAILED,
                  std::string{"FcPatternAddInteger failed for "} +
                      attribute.object);
    }
    return {};
  }

  Result<void> makePattern(const PatternSpec& spec, PatternHandle& out)
  {
    auto* created = api_.patternCreate();
    if (created == nullptr) {
      return fail(text_errors::LOOKUP_FAILED, "FcPatternCreate returned null");
    }
    out = PatternHandle{created, PatternDeleter{api_.patternDestroy}};
    if (!spec.family.empty()) {
      if (auto added = addString(StringAttribute{.pattern = out.get(),
                                                 .object = FC_FAMILY,
                                                 .value = spec.family});
          !added) {
        return added;
      }
    }
    if (!spec.locale.empty()) {
      if (auto added = addString(StringAttribute{.pattern = out.get(),
                                                 .object = FC_LANG,
                                                 .value = spec.locale});
          !added) {
        return added;
      }
    }
    if (auto added = addInteger(
            IntegerAttribute{.pattern = out.get(),
                             .object = FC_WEIGHT,
                             .value = api_.weightFromOpenType(spec.weight)});
        !added) {
      return added;
    }
    if (auto added =
            addInteger(IntegerAttribute{.pattern = out.get(),
                                        .object = FC_SLANT,
                                        .value = slantValue(spec.slant)});
        !added) {
      return added;
    }
    return addInteger(IntegerAttribute{.pattern = out.get(),
                                       .object = FC_WIDTH,
                                       .value = spec.stretch});
  }

  void substitute(FcPattern* pattern)
  {
    static_cast<void>(
        api_.configSubstitute(config_, pattern, FC_MATCH_PATTERN));
    if (api_.configSetDefaultSubstitute != nullptr) {
      api_.configSetDefaultSubstitute(config_, pattern);
    }
    else {
      api_.defaultSubstitute(pattern);
    }
  }

  Result<void> matchPattern(FcPattern* pattern, PatternHandle& out)
  {
    auto result = 0;
    out = PatternHandle{api_.fontMatch(config_, pattern, &result),
                        PatternDeleter{api_.patternDestroy}};
    if (!out) {
      return fail(text_errors::LOOKUP_FAILED,
                  "FcFontMatch returned no pattern");
    }
    return {};
  }

  Result<void> matchTo(FcPattern* pattern, FontFile& out)
  {
    auto matched = PatternHandle{};
    if (auto found = matchPattern(pattern, matched); !found) {
      return found;
    }
    return fileOf(matched.get(), out);
  }

  bool hasFamily(const FcPattern* pattern, std::string_view family) const
  {
    auto position = 0;
    auto* name = static_cast<FcChar8*>(nullptr);
    while (api_.patternGetString(pattern, FC_FAMILY, position, &name) ==
           FC_RESULT_MATCH) {
      if (equalsIgnoreCase(std::bit_cast<const char*>(name), family)) {
        return true;
      }
      ++position;
    }
    return false;
  }

  bool addsCoverage(const FcPattern* pattern,
                    std::vector<char32_t>& uncovered) const
  {
    auto* charset = static_cast<FcCharSet*>(nullptr);
    if (api_.patternGetCharSet(pattern, FC_CHARSET, 0, &charset) !=
            FC_RESULT_MATCH ||
        charset == nullptr) {
      return false;
    }
    const auto before = uncovered.size();
    std::erase_if(uncovered, [this, charset](char32_t codePoint) {
      return api_.charSetHasChar(charset,
                                 static_cast<std::uint32_t>(codePoint)) != 0;
    });
    return uncovered.size() != before;
  }

  Result<void> fileOf(const FcPattern* pattern, FontFile& out) const
  {
    auto* file = static_cast<FcChar8*>(nullptr);
    if (api_.patternGetString(pattern, FC_FILE, 0, &file) != FC_RESULT_MATCH ||
        file == nullptr) {
      return fail(text_errors::LOOKUP_FAILED, "the matched font has no file");
    }
    auto index = 0;
    if (api_.patternGetInteger(pattern, FC_INDEX, 0, &index) !=
            FC_RESULT_MATCH ||
        index < 0) {
      return fail(text_errors::LOOKUP_FAILED,
                  "the matched font has no face index");
    }
    const auto bits = static_cast<std::uint32_t>(index);
    out = FontFile{.path = std::bit_cast<const char*>(file),
                   .faceIndex = bits & FACE_INDEX_MASK,
                   .namedInstance = static_cast<std::uint16_t>(
                       bits >> NAMED_INSTANCE_SHIFT)};
    return {};
  }

  std::string library_;
  void* handle_ = nullptr;
  Api api_{};
  FcConfig* config_ = nullptr;
};
}

std::unique_ptr<FontBackend> openFontconfigFrom(std::string_view library)
{
  return std::make_unique<FontconfigBackend>(std::string{library});
}

std::unique_ptr<FontBackend> openPlatformBackend()
{
  return openFontconfigFrom(FONTCONFIG_LIBRARY);
}
}
