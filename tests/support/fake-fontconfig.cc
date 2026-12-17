#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace
{
inline constexpr int RESULT_MATCH = 0;
inline constexpr int RESULT_NO_MATCH = 1;
inline constexpr std::string_view DUPLICATE_MODE = "duplicate";

const char*& failureMode()
{
  static const char* mode = nullptr;
  return mode;
}

struct FcConfig
{
  int unused = 0;
};

struct Calls
{
  int fini = 0;
  int configGetCurrent = 0;
  int initLoadConfigAndFonts = 0;
  int configDestroy = 0;
  int staleUses = 0;
  int setDefaultSubstitute = 0;
  int defaultSubstitute = 0;
  int nullReferences = 0;
  int initOther = 0;
};

Calls& calls()
{
  static auto value = Calls{};
  return value;
}

std::vector<std::unique_ptr<FcConfig>>& configPool()
{
  static auto pool = std::vector<std::unique_ptr<FcConfig>>{};
  return pool;
}

std::vector<const FcConfig*>& liveConfigs()
{
  static auto live = std::vector<const FcConfig*>{};
  return live;
}

bool usable(const FcConfig* config)
{
  const auto& live = liveConfigs();
  if (std::ranges::find(live, config) != live.end()) {
    return true;
  }
  ++calls().staleUses;
  return false;
}

struct FakeFace
{
  std::string_view family;
  std::string_view file;
  int index;
  std::u32string_view covers;
};

struct VariableFace
{
  int index;
  int weight;
};

inline constexpr std::string_view VARIABLE_FAMILY = "Fake Variable";
inline constexpr std::string_view VARIABLE_FILE = NACAR_FAKE_VARIABLE_FONT;

inline constexpr auto VARIABLE_FACES = std::array<VariableFace, 3>{
    VariableFace{.index = 0, .weight = 400},
    VariableFace{.index = 2 * 65536, .weight = 700},
    VariableFace{.index = 3 * 65536, .weight = 900},
};

inline constexpr auto FACES = std::array<FakeFace, 3>{
    FakeFace{.family = "Fake Sans",
             .file = "/fake/fonts/sans.ttf",
             .index = 0,
             .covers = U"A"},
    FakeFace{.family = "Fake Serif",
             .file = "/fake/fonts/serif.ttc",
             .index = 2,
             .covers = U"A"},
    FakeFace{.family = "Fake Symbols",
             .file = "/fake/fonts/symbols.ttf",
             .index = 0,
             .covers = U"\u4e00"},
};

bool failing(std::string_view function, std::string_view object = {})
{
  if (failureMode() == nullptr) {
    return false;
  }
  const auto text = std::string_view{failureMode()};
  if (text == function) {
    return true;
  }
  return !object.empty() &&
         text == std::string{function} + ":" + std::string{object};
}

bool sameFamily(std::string_view left, std::string_view right)
{
  if (left.size() != right.size()) {
    return false;
  }
  for (auto index = std::size_t{0}; index < left.size(); ++index) {
    const auto a = left[index] >= 'A' && left[index] <= 'Z'
                       ? static_cast<char>(left[index] + ('a' - 'A'))
                       : left[index];
    const auto b = right[index] >= 'A' && right[index] <= 'Z'
                       ? static_cast<char>(right[index] + ('a' - 'A'))
                       : right[index];
    if (a != b) {
      return false;
    }
  }
  return true;
}

template <typename T>
T* allocate()
{
  return std::make_unique<T>().release();
}

template <typename T>
void deallocate(T* value)
{
  std::unique_ptr<T>{value};
}

struct FcCharSet
{
  std::vector<std::uint32_t> chars;
};

struct FcPattern
{
  std::string family;
  std::string lang;
  std::string file;
  int index = 0;
  int weight = 0;
  FcCharSet charset;
};

struct FcFontSet
{
  int nfont = 0;
  int sfont = 0;
  FcPattern** fonts = nullptr;
  std::vector<FcPattern*> storage;
};

FcPattern* patternFor(const FakeFace& face)
{
  auto* pattern = allocate<FcPattern>();
  pattern->family = std::string{face.family};
  pattern->file = std::string{face.file};
  pattern->index = face.index;
  pattern->charset.chars.assign(face.covers.begin(), face.covers.end());
  return pattern;
}

FcPattern* variablePatternFor(int weight)
{
  auto best = VARIABLE_FACES.begin();
  for (auto face = VARIABLE_FACES.begin(); face != VARIABLE_FACES.end();
       ++face) {
    if (std::abs(face->weight - weight) < std::abs(best->weight - weight)) {
      best = face;
    }
  }
  auto* pattern = allocate<FcPattern>();
  pattern->family = std::string{VARIABLE_FAMILY};
  pattern->file = std::string{VARIABLE_FILE};
  pattern->index = best->index;
  pattern->weight = best->weight;
  return pattern;
}
}

extern "C" {
void nacar_fake_fontconfig_fail(const char* mode)
{
  failureMode() = mode;
}

void nacar_fake_fontconfig_reset()
{
  calls() = Calls{};
}

int nacar_fake_fontconfig_count(const char* function)
{
  const auto& value = calls();
  const auto name = std::string_view{function};
  if (name == "FcFini") {
    return value.fini;
  }
  if (name == "FcConfigGetCurrent") {
    return value.configGetCurrent;
  }
  if (name == "FcInitLoadConfigAndFonts") {
    return value.initLoadConfigAndFonts;
  }
  if (name == "FcConfigDestroy") {
    return value.configDestroy;
  }
  if (name == "stale") {
    return value.staleUses;
  }
  if (name == "FcConfigSetDefaultSubstitute") {
    return value.setDefaultSubstitute;
  }
  if (name == "FcDefaultSubstitute") {
    return value.defaultSubstitute;
  }
  if (name == "nullReferences") {
    return value.nullReferences;
  }
  if (name == "FcInitOther") {
    return value.initOther;
  }
  return -1;
}

int nacar_fake_fontconfig_live()
{
  return static_cast<int>(liveConfigs().size());
}

void fcFini() __asm__("FcFini");
void fcFini()
{
  ++calls().fini;
}

FcConfig* fcConfigGetCurrent() __asm__("FcConfigGetCurrent");
FcConfig* fcConfigGetCurrent()
{
  ++calls().configGetCurrent;
  return nullptr;
}

FcConfig* fcInitLoadConfigAndFonts() __asm__("FcInitLoadConfigAndFonts");
FcConfig* fcInitLoadConfigAndFonts()
{
  ++calls().initLoadConfigAndFonts;
  if (failing("FcInitLoadConfigAndFonts")) {
    return nullptr;
  }
  configPool().push_back(std::make_unique<FcConfig>());
  liveConfigs().push_back(configPool().back().get());
  return configPool().back().get();
}

void fcConfigDestroy(FcConfig* config) __asm__("FcConfigDestroy");
void fcConfigDestroy(FcConfig* config)
{
  ++calls().configDestroy;
  if (usable(config)) {
    std::erase(liveConfigs(), config);
  }
}

int fcConfigSubstitute(const FcConfig* config, FcPattern*,
                       int) __asm__("FcConfigSubstitute");
int fcConfigSubstitute(const FcConfig* config, FcPattern*, int)
{
  if (!usable(config)) {
    return 0;
  }
  return failing("FcConfigSubstitute") ? 0 : 1;
}

void fcDefaultSubstitute(FcPattern*) __asm__("FcDefaultSubstitute");
void fcDefaultSubstitute(FcPattern*)
{
  ++calls().defaultSubstitute;
}

int fcInit() __asm__("FcInit");
int fcInit()
{
  ++calls().initOther;
  return 1;
}

FcConfig* fcInitLoadConfig() __asm__("FcInitLoadConfig");
FcConfig* fcInitLoadConfig()
{
  ++calls().initOther;
  return nullptr;
}

void fcInitReinitialize() __asm__("FcInitReinitialize");
void fcInitReinitialize()
{
  ++calls().initOther;
}

void fcInitBringUptoDate() __asm__("FcInitBringUptoDate");
void fcInitBringUptoDate()
{
  ++calls().initOther;
}

#ifndef NACAR_FAKE_LEGACY
void fcConfigSetDefaultSubstitute(const FcConfig* config, FcPattern*) __asm__(
    "FcConfigSetDefaultSubstitute");
void fcConfigSetDefaultSubstitute(const FcConfig* config, FcPattern*)
{
  ++calls().setDefaultSubstitute;
  if (config == nullptr) {
    ++calls().nullReferences;
    return;
  }
  static_cast<void>(usable(config));
}
#endif

FcPattern* fcPatternCreate() __asm__("FcPatternCreate");
FcPattern* fcPatternCreate()
{
  return failing("FcPatternCreate") ? nullptr : allocate<FcPattern>();
}

void fcPatternDestroy(FcPattern* pattern) __asm__("FcPatternDestroy");
void fcPatternDestroy(FcPattern* pattern)
{
  deallocate(pattern);
}

int fcPatternAddString(FcPattern* pattern, const char* object,
                       const char* value) __asm__("FcPatternAddString");
int fcPatternAddString(FcPattern* pattern, const char* object,
                       const char* value)
{
  if (failing("FcPatternAddString", object)) {
    return 0;
  }
  const auto key = std::string_view{object};
  const auto text = std::string{value};
  if (key == "family") {
    pattern->family = text;
  }
  else if (key == "lang") {
    pattern->lang = text;
  }
  return 1;
}

int fcPatternAddInteger(FcPattern* pattern, const char* object,
                        int value) __asm__("FcPatternAddInteger");
int fcPatternAddInteger(FcPattern* pattern, const char* object, int value)
{
  if (failing("FcPatternAddInteger", object)) {
    return 0;
  }
  if (std::string_view{object} == "weight") {
    pattern->weight = value;
  }
  return 1;
}

int fcPatternAddCharSet(FcPattern*, const char* object,
                        const FcCharSet*) __asm__("FcPatternAddCharSet");
int fcPatternAddCharSet(FcPattern*, const char* object, const FcCharSet*)
{
  return failing("FcPatternAddCharSet", object) ? 0 : 1;
}

int fcPatternGetString(FcPattern* pattern, const char* object, int id,
                       char** out) __asm__("FcPatternGetString");
int fcPatternGetString(FcPattern* pattern, const char* object, int id,
                       char** out)
{
  const auto key = std::string_view{object};
  if (failing("FcPatternGetString", key) || id != 0) {
    return RESULT_NO_MATCH;
  }
  auto* text = static_cast<char*>(nullptr);
  if (key == "family" && !pattern->family.empty()) {
    text = pattern->family.data();
  }
  else if (key == "file" && !pattern->file.empty()) {
    text = pattern->file.data();
  }
  if (text == nullptr) {
    return RESULT_NO_MATCH;
  }
  *out = text;
  return RESULT_MATCH;
}

int fcPatternGetInteger(const FcPattern* pattern, const char* object, int id,
                        int* out) __asm__("FcPatternGetInteger");
int fcPatternGetInteger(const FcPattern* pattern, const char* object, int id,
                        int* out)
{
  if (failing("FcPatternGetInteger", object) || id != 0 ||
      std::string_view{object} != "index" || pattern->file.empty()) {
    return RESULT_NO_MATCH;
  }
  *out = pattern->index;
  return RESULT_MATCH;
}

int fcPatternGetCharSet(FcPattern* pattern, const char* object, int id,
                        FcCharSet** out) __asm__("FcPatternGetCharSet");
int fcPatternGetCharSet(FcPattern* pattern, const char* object, int id,
                        FcCharSet** out)
{
  if (failing("FcPatternGetCharSet", object) || id != 0 ||
      std::string_view{object} != "charset" || pattern->file.empty()) {
    return RESULT_NO_MATCH;
  }
  *out = &pattern->charset;
  return RESULT_MATCH;
}

FcCharSet* fcCharSetCreate() __asm__("FcCharSetCreate");
FcCharSet* fcCharSetCreate()
{
  return failing("FcCharSetCreate") ? nullptr : allocate<FcCharSet>();
}

int fcCharSetAddChar(FcCharSet* set,
                     std::uint32_t character) __asm__("FcCharSetAddChar");
int fcCharSetAddChar(FcCharSet* set, std::uint32_t character)
{
  if (failing("FcCharSetAddChar")) {
    return 0;
  }
  set->chars.push_back(character);
  return 1;
}

#ifndef NACAR_FAKE_NO_CHARSET_HAS_CHAR
int fcCharSetHasChar(const FcCharSet* set,
                     std::uint32_t character) __asm__("FcCharSetHasChar");
int fcCharSetHasChar(const FcCharSet* set, std::uint32_t character)
{
  return std::ranges::find(set->chars, character) != set->chars.end() ? 1 : 0;
}
#endif

void fcCharSetDestroy(FcCharSet* set) __asm__("FcCharSetDestroy");
void fcCharSetDestroy(FcCharSet* set)
{
  deallocate(set);
}

FcPattern* fcFontMatch(const FcConfig* config, const FcPattern* request,
                       int* result) __asm__("FcFontMatch");
FcPattern* fcFontMatch(const FcConfig* config, const FcPattern* request,
                       int* result)
{
  if (!usable(config) || failing("FcFontMatch")) {
    return nullptr;
  }
  *result = RESULT_MATCH;
  if (sameFamily(VARIABLE_FAMILY, request->family)) {
    return variablePatternFor(request->weight);
  }
  for (const auto& face : FACES) {
    if (sameFamily(face.family, request->family)) {
      return patternFor(face);
    }
  }
  return patternFor(FACES.at(0));
}

FcFontSet* fcFontSort(const FcConfig* config, FcPattern*, int, FcCharSet**,
                      int* result) __asm__("FcFontSort");
FcFontSet* fcFontSort(const FcConfig* config, FcPattern*, int, FcCharSet**,
                      int* result)
{
  if (!usable(config) || failing("FcFontSort")) {
    return nullptr;
  }
  *result = RESULT_MATCH;
  const auto duplicate = failing("FcFontSort", DUPLICATE_MODE);
  const auto count = duplicate ? FACES.size() * 2 : FACES.size();
  auto* set = allocate<FcFontSet>();
  set->nfont = static_cast<int>(count);
  set->sfont = static_cast<int>(count);
  for (auto index = std::size_t{0}; index < count; ++index) {
    set->storage.push_back(patternFor(FACES.at(index % FACES.size())));
  }
  set->fonts = set->storage.data();
  return set;
}

void fcFontSetDestroy(FcFontSet* set) __asm__("FcFontSetDestroy");
void fcFontSetDestroy(FcFontSet* set)
{
  for (auto index = 0; index < set->nfont; ++index) {
    deallocate(set->fonts[index]);
  }
  deallocate(set);
}

int fcWeightFromOpenType(int weight) __asm__("FcWeightFromOpenType");
int fcWeightFromOpenType(int weight)
{
  return failing("FcWeightFromOpenType") ? -1 : weight;
}
}
