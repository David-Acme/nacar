#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <windows.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <dwrite.h>
#include <dwrite_2.h>
#include <dwrite_3.h>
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
inline constexpr const wchar_t* DWRITE_LIBRARY = L"dwrite.dll";
inline constexpr const char* DWRITE_CREATE_FACTORY = "DWriteCreateFactory";
inline constexpr std::array<std::uint16_t, 9> STRETCH_PERCENT = {50,  63,  75,
                                                                 88,  100, 113,
                                                                 125, 150, 200};
inline constexpr char32_t UTF16_SUPPLEMENTARY_BASE = 0x10000;
inline constexpr char16_t UTF16_HIGH_SURROGATE_BASE = 0xD800;
inline constexpr char16_t UTF16_LOW_SURROGATE_BASE = 0xDC00;
inline constexpr char32_t UTF16_TEN_BITS = 0x3FF;
inline constexpr int UTF16_SHIFT = 10;

using DWriteCreateFactoryFn = HRESULT(__stdcall*)(DWRITE_FACTORY_TYPE, REFIID,
                                                  IUnknown**);

template <typename Interface>
struct ComRelease
{
  void operator()(Interface* object) const { object->Release(); }
};

template <typename Interface>
using ComPtr = std::unique_ptr<Interface, ComRelease<Interface>>;

template <typename Interface>
ComPtr<Interface> adopt(Interface* object)
{
  return ComPtr<Interface>{object};
}

class ModuleHandle final
{
public:
  explicit ModuleHandle(HMODULE module) : module_{module} {}
  ~ModuleHandle()
  {
    if (module_ != nullptr) {
      FreeLibrary(module_);
    }
  }

  ModuleHandle(const ModuleHandle&) = delete;
  ModuleHandle& operator=(const ModuleHandle&) = delete;
  ModuleHandle(ModuleHandle&&) = delete;
  ModuleHandle& operator=(ModuleHandle&&) = delete;

  HMODULE get() const noexcept { return module_; }

private:
  HMODULE module_;
};

Result<void> checked(HRESULT hr, std::string_view call)
{
  if (SUCCEEDED(hr)) {
    return {};
  }
  return fail(text_errors::LOOKUP_FAILED,
              std::string{call} + " failed with HRESULT " + std::to_string(hr));
}

Result<void> opened(HRESULT hr, std::string_view call)
{
  if (SUCCEEDED(hr)) {
    return {};
  }
  return fail(text_errors::BACKEND_UNAVAILABLE,
              std::string{call} + " failed with HRESULT " + std::to_string(hr));
}

std::wstring toWide(std::string_view text)
{
  if (text.empty()) {
    return {};
  }
  const auto length =
      MultiByteToWideChar(CP_UTF8, 0, text.data(),
                          static_cast<int>(text.size()), nullptr, 0);
  auto wide = std::wstring(static_cast<std::size_t>(length), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                      wide.data(), length);
  return wide;
}

std::string toUtf8(std::wstring_view wide)
{
  if (wide.empty()) {
    return {};
  }
  const auto length = WideCharToMultiByte(CP_UTF8, 0, wide.data(),
                                          static_cast<int>(wide.size()),
                                          nullptr, 0, nullptr, nullptr);
  auto text = std::string(static_cast<std::size_t>(length), '\0');
  WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()),
                      text.data(), length, nullptr, nullptr);
  return text;
}

void appendUtf16(std::u16string& out, char32_t value)
{
  if (value < UTF16_SUPPLEMENTARY_BASE) {
    out.push_back(static_cast<char16_t>(value));
    return;
  }
  const auto offset = value - UTF16_SUPPLEMENTARY_BASE;
  out.push_back(static_cast<char16_t>(UTF16_HIGH_SURROGATE_BASE +
                                      (offset >> UTF16_SHIFT)));
  out.push_back(static_cast<char16_t>(UTF16_LOW_SURROGATE_BASE +
                                      (offset & UTF16_TEN_BITS)));
}

DWRITE_FONT_STYLE styleOf(Slant slant)
{
  switch (slant) {
    case Slant::italic:
      return DWRITE_FONT_STYLE_ITALIC;
    case Slant::oblique:
      return DWRITE_FONT_STYLE_OBLIQUE;
    case Slant::upright:
      break;
  }
  return DWRITE_FONT_STYLE_NORMAL;
}

DWRITE_FONT_STRETCH stretchOf(std::uint16_t percent)
{
  auto best = std::size_t{0};
  for (auto index = std::size_t{1}; index < STRETCH_PERCENT.size(); ++index) {
    const auto distance = std::abs(static_cast<int>(percent) -
                                   static_cast<int>(STRETCH_PERCENT[index]));
    const auto bestDistance = std::abs(static_cast<int>(percent) -
                                       static_cast<int>(STRETCH_PERCENT[best]));
    if (distance < bestDistance) {
      best = index;
    }
  }
  return static_cast<DWRITE_FONT_STRETCH>(best + 1);
}

std::uint32_t openTypeTag(DWRITE_FONT_AXIS_TAG tag)
{
  const auto value = static_cast<std::uint32_t>(tag);
  return ((value & 0xFFU) << 24U) | ((value & 0xFF00U) << 8U) |
         ((value >> 8U) & 0xFF00U) | (value >> 24U);
}

Result<void> axesOf(IDWriteFontFace* face, FontFile& out)
{
  auto* face5Raw = static_cast<IDWriteFontFace5*>(nullptr);
  if (auto ok = checked(face->QueryInterface(__uuidof(IDWriteFontFace5),
                                             std::bit_cast<void**>(&face5Raw)),
                        "IDWriteFontFace::QueryInterface IDWriteFontFace5");
      !ok) {
    return ok;
  }
  const auto face5 = adopt(face5Raw);

  const auto count = face5->GetFontAxisValueCount();
  if (count > MAX_FONT_AXES) {
    return fail(text_errors::TOO_MANY_AXES);
  }
  auto values = std::array<DWRITE_FONT_AXIS_VALUE, MAX_FONT_AXES>{};
  if (auto ok = checked(face5->GetFontAxisValues(values.data(), count),
                        "IDWriteFontFace5::GetFontAxisValues");
      !ok) {
    return ok;
  }
  out.axisCount = static_cast<std::uint8_t>(count);
  for (auto index = UINT32{0}; index < count; ++index) {
    out.axes[index] = FontAxisValue{.tag = openTypeTag(values[index].axisTag),
                                    .value = values[index].value};
  }
  return {};
}

Result<void> fileOf(IDWriteFont* font, FontFile& out)
{
  auto* faceRaw = static_cast<IDWriteFontFace*>(nullptr);
  if (auto ok = checked(font->CreateFontFace(&faceRaw),
                        "IDWriteFont::CreateFontFace");
      !ok) {
    return ok;
  }
  const auto face = adopt(faceRaw);

  auto count = UINT32{0};
  if (auto ok =
          checked(face->GetFiles(&count, nullptr), "IDWriteFontFace::GetFiles");
      !ok) {
    return ok;
  }
  if (count != 1) {
    return fail(text_errors::LOOKUP_FAILED,
                "the font is not made of exactly one file");
  }
  auto* fileRaw = static_cast<IDWriteFontFile*>(nullptr);
  if (auto ok = checked(face->GetFiles(&count, &fileRaw),
                        "IDWriteFontFace::GetFiles");
      !ok) {
    return ok;
  }
  const auto file = adopt(fileRaw);

  auto* loaderRaw = static_cast<IDWriteFontFileLoader*>(nullptr);
  if (auto ok =
          checked(file->GetLoader(&loaderRaw), "IDWriteFontFile::GetLoader");
      !ok) {
    return ok;
  }
  const auto loader = adopt(loaderRaw);

  auto* localRaw = static_cast<IDWriteLocalFontFileLoader*>(nullptr);
  if (auto ok =
          checked(loader->QueryInterface(__uuidof(IDWriteLocalFontFileLoader),
                                         std::bit_cast<void**>(&localRaw)),
                  "IDWriteFontFileLoader::QueryInterface");
      !ok) {
    return fail(text_errors::LOOKUP_FAILED,
                "the font loader is not a local file loader");
  }
  const auto local = adopt(localRaw);

  const void* key = nullptr;
  auto keySize = UINT32{0};
  if (auto ok = checked(file->GetReferenceKey(&key, &keySize),
                        "IDWriteFontFile::GetReferenceKey");
      !ok) {
    return ok;
  }
  auto length = UINT32{0};
  if (auto ok = checked(local->GetFilePathLengthFromKey(key, keySize, &length),
                        "IDWriteLocalFontFileLoader::GetFilePathLengthFromKey");
      !ok) {
    return ok;
  }
  auto wide = std::wstring(static_cast<std::size_t>(length) + 1, L'\0');
  if (auto ok = checked(local->GetFilePathFromKey(key, keySize, wide.data(),
                                                  length + 1),
                        "IDWriteLocalFontFileLoader::GetFilePathFromKey");
      !ok) {
    return ok;
  }
  wide.resize(length);
  out = FontFile{.path = toUtf8(wide), .faceIndex = face->GetIndex()};
  return axesOf(face.get(), out);
}

class CodePointSource final : public IDWriteTextAnalysisSource
{
public:
  CodePointSource(std::u16string text, std::wstring locale)
      : text_{std::move(text)}, locale_{std::move(locale)}
  {
  }

  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** object) override
  {
    if (IsEqualGUID(riid, __uuidof(IDWriteTextAnalysisSource)) ||
        IsEqualGUID(riid, __uuidof(IUnknown))) {
      *object = static_cast<IDWriteTextAnalysisSource*>(this);
      AddRef();
      return S_OK;
    }
    *object = nullptr;
    return E_NOINTERFACE;
  }

  ULONG STDMETHODCALLTYPE AddRef() override { return ++references_; }

  ULONG STDMETHODCALLTYPE Release() override { return --references_; }

  HRESULT STDMETHODCALLTYPE GetTextAtPosition(UINT32 textPosition,
                                              WCHAR const** textString,
                                              UINT32* textLength) override
  {
    const auto total = static_cast<UINT32>(text_.size());
    if (textPosition >= total) {
      *textString = nullptr;
      *textLength = 0;
      return S_OK;
    }
    *textString = std::bit_cast<const WCHAR*>(text_.data()) + textPosition;
    *textLength = total - textPosition;
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE GetTextBeforePosition(UINT32 textPosition,
                                                  WCHAR const** textString,
                                                  UINT32* textLength) override
  {
    if (textPosition == 0 || textPosition > text_.size()) {
      *textString = nullptr;
      *textLength = 0;
      return S_OK;
    }
    *textString = std::bit_cast<const WCHAR*>(text_.data());
    *textLength = textPosition;
    return S_OK;
  }

  DWRITE_READING_DIRECTION STDMETHODCALLTYPE
  GetParagraphReadingDirection() override
  {
    return DWRITE_READING_DIRECTION_LEFT_TO_RIGHT;
  }

  HRESULT STDMETHODCALLTYPE GetLocaleName(UINT32 textPosition,
                                          UINT32* textLength,
                                          WCHAR const** localeName) override
  {
    *textLength = static_cast<UINT32>(text_.size()) - textPosition;
    *localeName = locale_.c_str();
    return S_OK;
  }

  HRESULT STDMETHODCALLTYPE
  GetNumberSubstitution(UINT32 textPosition, UINT32* textLength,
                        IDWriteNumberSubstitution** numberSubstitution) override
  {
    *textLength = static_cast<UINT32>(text_.size()) - textPosition;
    *numberSubstitution = nullptr;
    return S_OK;
  }

private:
  std::u16string text_;
  std::wstring locale_;
  ULONG references_ = 1;
};

class DirectWriteBackend final : public FontBackend
{
public:
  DirectWriteBackend() = default;

  Result<void> open() override
  {
    module_ = std::make_unique<ModuleHandle>(
        LoadLibraryExW(DWRITE_LIBRARY, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32));
    if (module_->get() == nullptr) {
      return fail(text_errors::BACKEND_UNAVAILABLE,
                  "LoadLibraryExW dwrite.dll failed with " +
                      std::to_string(GetLastError()));
    }
    const auto procedure =
        GetProcAddress(module_->get(), DWRITE_CREATE_FACTORY);
    if (procedure == nullptr) {
      return fail(text_errors::BACKEND_UNAVAILABLE,
                  "dwrite.dll has no DWriteCreateFactory");
    }
    const auto create = std::bit_cast<DWriteCreateFactoryFn>(procedure);
    auto* factoryRaw = static_cast<IDWriteFactory*>(nullptr);
    if (auto ok =
            opened(create(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                          std::bit_cast<IUnknown**>(&factoryRaw)),
                   "DWriteCreateFactory");
        !ok) {
      return ok;
    }
    factory_ = adopt(factoryRaw);

    auto* factory2Raw = static_cast<IDWriteFactory2*>(nullptr);
    if (auto ok = opened(factory_->QueryInterface(__uuidof(IDWriteFactory2),
                                                  std::bit_cast<void**>(
                                                      &factory2Raw)),
                         "IDWriteFactory2 (Windows 8.1 or later)");
        !ok) {
      return ok;
    }
    const auto factory2 = adopt(factory2Raw);

    auto* fallbackRaw = static_cast<IDWriteFontFallback*>(nullptr);
    if (auto ok = opened(factory2->GetSystemFontFallback(&fallbackRaw),
                         "IDWriteFactory2::GetSystemFontFallback");
        !ok) {
      return ok;
    }
    fallback_ = adopt(fallbackRaw);

    auto* collectionRaw = static_cast<IDWriteFontCollection*>(nullptr);
    if (auto ok = opened(factory_->GetSystemFontCollection(&collectionRaw),
                         "IDWriteFactory::GetSystemFontCollection");
        !ok) {
      return ok;
    }
    collection_ = adopt(collectionRaw);
    return {};
  }

  Result<void> systemUiFont(const FontQuery& query, FontFile& out) override
  {
    auto metrics = NONCLIENTMETRICSW{};
    metrics.cbSize = sizeof(metrics);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics),
                              &metrics, 0) == 0) {
      return fail(text_errors::LOOKUP_FAILED,
                  "SystemParametersInfoW failed with " +
                      std::to_string(GetLastError()));
    }
    auto request = query;
    request.family =
        toUtf8(std::wstring_view{metrics.lfMessageFont.lfFaceName});
    return matchFamily(request, out);
  }

  Result<void> findFont(const FontQuery& query, FontFile& out) override
  {
    return matchFamily(query, out);
  }

  Result<void> fallbackFonts(const FallbackQuery& query,
                             std::vector<FontFile>& out) override
  {
    auto text = std::u16string{};
    for (const auto codePoint : query.codePoints) {
      appendUtf16(text, codePoint);
    }
    const auto total = static_cast<UINT32>(text.size());
    const auto primary = toWide(query.primaryFamily);
    const auto locale = toWide(query.locale);
    auto source = CodePointSource{std::move(text), locale};

    out.clear();
    auto position = UINT32{0};
    while (position < total) {
      auto mappedLength = UINT32{0};
      auto* mappedRaw = static_cast<IDWriteFont*>(nullptr);
      auto scale = FLOAT{1.0F};
      if (auto ok = checked(fallback_->MapCharacters(&source, position,
                                                     total - position,
                                                     collection_.get(),
                                                     primary.empty()
                                                         ? nullptr
                                                         : primary.c_str(),
                                                     DWRITE_FONT_WEIGHT_NORMAL,
                                                     DWRITE_FONT_STYLE_NORMAL,
                                                     DWRITE_FONT_STRETCH_NORMAL,
                                                     &mappedLength, &mappedRaw,
                                                     &scale),
                            "IDWriteFontFallback::MapCharacters");
          !ok) {
        return ok;
      }
      if (mappedLength == 0) {
        return fail(text_errors::LOOKUP_FAILED,
                    "MapCharacters mapped no characters");
      }
      position += mappedLength;
      if (mappedRaw == nullptr) {
        continue;
      }
      const auto mapped = adopt(mappedRaw);
      auto candidate = FontFile{};
      if (auto found = fileOf(mapped.get(), candidate); !found) {
        if (is(found.error(), text_errors::TOO_MANY_AXES)) {
          return found;
        }
        continue;
      }
      const auto duplicate =
          std::ranges::any_of(out, [&candidate](const FontFile& known) {
            return known.path == candidate.path &&
                   known.faceIndex == candidate.faceIndex;
          });
      if (!duplicate) {
        out.push_back(std::move(candidate));
      }
    }
    return {};
  }

private:
  Result<void> matchFamily(const FontQuery& query, FontFile& out)
  {
    const auto family = toWide(query.family);
    auto index = UINT32{0};
    BOOL exists = 0;
    if (auto ok = checked(collection_->FindFamilyName(family.c_str(), &index,
                                                      &exists),
                          "IDWriteFontCollection::FindFamilyName");
        !ok) {
      return ok;
    }
    if (exists == 0) {
      return fail(text_errors::NO_MATCH, "no installed family has the name");
    }
    auto* familyRaw = static_cast<IDWriteFontFamily*>(nullptr);
    if (auto ok = checked(collection_->GetFontFamily(index, &familyRaw),
                          "IDWriteFontCollection::GetFontFamily");
        !ok) {
      return ok;
    }
    const auto fontFamily = adopt(familyRaw);
    auto* fontRaw = static_cast<IDWriteFont*>(nullptr);
    if (auto ok = checked(fontFamily->GetFirstMatchingFont(
                              static_cast<DWRITE_FONT_WEIGHT>(query.weight),
                              stretchOf(query.stretch), styleOf(query.slant),
                              &fontRaw),
                          "IDWriteFontFamily::GetFirstMatchingFont");
        !ok) {
      return ok;
    }
    const auto font = adopt(fontRaw);
    return fileOf(font.get(), out);
  }

  std::unique_ptr<ModuleHandle> module_;
  ComPtr<IDWriteFactory> factory_;
  ComPtr<IDWriteFontCollection> collection_;
  ComPtr<IDWriteFontFallback> fallback_;
};
}

std::unique_ptr<FontBackend> openPlatformBackend()
{
  return std::make_unique<DirectWriteBackend>();
}
}
