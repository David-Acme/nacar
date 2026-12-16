#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace
{
inline constexpr int RESULT_MATCH = 0;
inline constexpr int RESULT_NO_MATCH = 1;
inline constexpr std::string_view DUPLICATE_MODE = "duplicate";

const char* failureMode = nullptr;

struct FakeFace
{
  std::string_view family;
  std::string_view file;
  int index;
};

inline constexpr auto FACES = std::array<FakeFace, 2>{
    FakeFace{.family = "Fake Sans", .file = "/fake/fonts/sans.ttf", .index = 0},
    FakeFace{.family = "Fake Serif",
             .file = "/fake/fonts/serif.ttc",
             .index = 2},
};

bool failing(std::string_view function, std::string_view object = {})
{
  if (failureMode == nullptr) {
    return false;
  }
  const auto text = std::string_view{failureMode};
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
}

struct FcConfig
{
  int unused = 0;
};

struct FcPattern
{
  std::string family{};
  std::string lang{};
  std::string file{};
  int index = 0;
};

struct FcCharSet
{
  std::vector<std::uint32_t> chars{};
};

struct FcFontSet
{
  int nfont;
  int sfont;
  FcPattern** fonts;
};

namespace
{
FcPattern* patternFor(const FakeFace& face)
{
  auto* pattern = allocate<FcPattern>();
  pattern->family = std::string{face.family};
  pattern->file = std::string{face.file};
  pattern->index = face.index;
  return pattern;
}
}

extern "C" {
void nacar_fake_fontconfig_fail(const char* mode)
{
  failureMode = mode;
}

FcConfig* FcConfigGetCurrent()
{
  static auto config = FcConfig{};
  return failing("FcConfigGetCurrent") ? nullptr : &config;
}

int FcConfigSubstitute(FcConfig*, FcPattern*, int)
{
  return failing("FcConfigSubstitute") ? 0 : 1;
}

void FcDefaultSubstitute(FcPattern*) {}

FcPattern* FcPatternCreate()
{
  return failing("FcPatternCreate") ? nullptr : allocate<FcPattern>();
}

void FcPatternDestroy(FcPattern* pattern)
{
  deallocate(pattern);
}

int FcPatternAddString(FcPattern* pattern, const char* object,
                       const unsigned char* value)
{
  if (failing("FcPatternAddString", object)) {
    return 0;
  }
  const auto key = std::string_view{object};
  const auto text = std::string{reinterpret_cast<const char*>(value)};
  if (key == "family") {
    pattern->family = text;
  }
  else if (key == "lang") {
    pattern->lang = text;
  }
  return 1;
}

int FcPatternAddInteger(FcPattern*, const char* object, int)
{
  return failing("FcPatternAddInteger", object) ? 0 : 1;
}

int FcPatternAddCharSet(FcPattern*, const char* object, const FcCharSet*)
{
  return failing("FcPatternAddCharSet", object) ? 0 : 1;
}

int FcPatternGetString(const FcPattern* pattern, const char* object, int id,
                       unsigned char** out)
{
  const auto key = std::string_view{object};
  if (failing("FcPatternGetString", key) || id != 0) {
    return RESULT_NO_MATCH;
  }
  auto* text = static_cast<const char*>(nullptr);
  if (key == "family" && !pattern->family.empty()) {
    text = pattern->family.c_str();
  }
  else if (key == "file" && !pattern->file.empty()) {
    text = pattern->file.c_str();
  }
  if (text == nullptr) {
    return RESULT_NO_MATCH;
  }
  *out = reinterpret_cast<unsigned char*>(const_cast<char*>(text));
  return RESULT_MATCH;
}

int FcPatternGetInteger(const FcPattern* pattern, const char* object, int id,
                        int* out)
{
  if (failing("FcPatternGetInteger", object) || id != 0 ||
      std::string_view{object} != "index" || pattern->file.empty()) {
    return RESULT_NO_MATCH;
  }
  *out = pattern->index;
  return RESULT_MATCH;
}

FcCharSet* FcCharSetCreate()
{
  return failing("FcCharSetCreate") ? nullptr : allocate<FcCharSet>();
}

int FcCharSetAddChar(FcCharSet* set, std::uint32_t character)
{
  if (failing("FcCharSetAddChar")) {
    return 0;
  }
  set->chars.push_back(character);
  return 1;
}

void FcCharSetDestroy(FcCharSet* set)
{
  deallocate(set);
}

FcPattern* FcFontMatch(FcConfig*, FcPattern* request, int* result)
{
  if (failing("FcFontMatch")) {
    return nullptr;
  }
  *result = RESULT_MATCH;
  for (const auto& face : FACES) {
    if (sameFamily(face.family, request->family)) {
      return patternFor(face);
    }
  }
  return patternFor(FACES[0]);
}

FcFontSet* FcFontSort(FcConfig*, FcPattern*, int, FcCharSet**, int* result)
{
  if (failing("FcFontSort")) {
    return nullptr;
  }
  *result = RESULT_MATCH;
  const auto duplicate = failing("FcFontSort", DUPLICATE_MODE);
  const auto count = duplicate ? FACES.size() * 2 : FACES.size();
  auto* set = allocate<FcFontSet>();
  set->nfont = static_cast<int>(count);
  set->sfont = static_cast<int>(count);
  set->fonts = std::make_unique<FcPattern*[]>(count).release();
  for (auto index = std::size_t{0}; index < count; ++index) {
    set->fonts[index] = patternFor(FACES[index % FACES.size()]);
  }
  return set;
}

void FcFontSetDestroy(FcFontSet* set)
{
  for (auto index = 0; index < set->nfont; ++index) {
    deallocate(set->fonts[index]);
  }
  std::unique_ptr<FcPattern*[]>{set->fonts};
  deallocate(set);
}

int FcWeightFromOpenType(int weight)
{
  return failing("FcWeightFromOpenType") ? -1 : weight;
}
}
