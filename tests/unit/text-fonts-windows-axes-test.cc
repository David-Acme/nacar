#include "text/fonts/font-axis-values.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-windows-axes.hxx"
#include "text/fonts/fonts-windows-com.hxx"
#include "windowsAxesTestFonts.hxx"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <dwrite_3.h>
#include <guiddef.h>
#include <libloaderapi.h>
#include <span>
#include <string_view>
#include <unknwnbase.h>
#include <winerror.h>

using nacar::text::fonts::directWriteTagToOpenType;
using nacar::text::fonts::FontFile;
using nacar::text::fonts::dwrite::adopt;
using nacar::text::fonts::dwrite::axesOf;

namespace
{
constexpr auto WGHT = std::uint32_t{0x77676874};
constexpr auto ITAL = std::uint32_t{0x6974616C};
constexpr auto SLNT = std::uint32_t{0x736C6E74};
constexpr auto DIRECTWRITE_FACTORY6_IID =
    GUID{.Data1 = 0xf3744d80,
         .Data2 = 0x21f7,
         .Data3 = 0x42eb,
         .Data4 = {0xb3, 0x5d, 0x99, 0x5b, 0xc7, 0x2f, 0xc2, 0x23}};
constexpr auto VARIABLE_FONT_NAME = std::string_view{"nacar-test-variable.ttf"};

std::span<const std::byte> variableFontBytes()
{
  for (const auto& file : nacar::test::windowsAxesTestFonts()) {
    if (file.name == VARIABLE_FONT_NAME) {
      return std::as_bytes(file.bytes);
    }
  }
  return {};
}

bool runningUnderWine()
{
  return GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") !=
         nullptr;
}

FontFile axesOfVariableFace(std::span<const DWRITE_FONT_AXIS_VALUE> values)
{
  auto* unknownRaw = static_cast<IUnknown*>(nullptr);
  REQUIRE(
      SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                    DIRECTWRITE_FACTORY6_IID, &unknownRaw)));
  const auto unknown = adopt(unknownRaw);
  auto* factoryRaw = static_cast<IDWriteFactory6*>(nullptr);
  REQUIRE(SUCCEEDED(unknown->QueryInterface(&factoryRaw)));
  const auto factory = adopt(factoryRaw);

  auto* loaderRaw = static_cast<IDWriteInMemoryFontFileLoader*>(nullptr);
  REQUIRE(SUCCEEDED(factory->CreateInMemoryFontFileLoader(&loaderRaw)));
  const auto loader = adopt(loaderRaw);
  REQUIRE(SUCCEEDED(factory->RegisterFontFileLoader(loader.get())));

  const auto data = variableFontBytes();
  REQUIRE(!data.empty());
  auto* fontFileRaw = static_cast<IDWriteFontFile*>(nullptr);
  REQUIRE(SUCCEEDED(
      loader->CreateInMemoryFontFileReference(factory.get(), data.data(),
                                              static_cast<std::uint32_t>(
                                                  data.size()),
                                              nullptr, &fontFileRaw)));
  const auto fontFile = adopt(fontFileRaw);

  auto* resourceRaw = static_cast<IDWriteFontResource*>(nullptr);
  REQUIRE(
      SUCCEEDED(factory->CreateFontResource(fontFile.get(), 0, &resourceRaw)));
  const auto resource = adopt(resourceRaw);

  auto* faceRaw = static_cast<IDWriteFontFace5*>(nullptr);
  REQUIRE(SUCCEEDED(
      resource->CreateFontFace(DWRITE_FONT_SIMULATIONS_NONE, values.data(),
                               static_cast<std::uint32_t>(values.size()),
                               &faceRaw)));
  const auto face = adopt(faceRaw);

  auto out = FontFile{};
  const auto converted = axesOf(face.get(), out);
  if (!converted) {
    FAIL(converted.error().detail);
  }
  return out;
}
}

TEST_CASE(
    "a variable face reports each axis in font order with its OpenType tag")
{
  const auto file = axesOfVariableFace({});
  if (runningUnderWine()) {
    REQUIRE(file.axisCount == 0);
    return;
  }
  REQUIRE(file.axisCount == 3);
  CHECK(file.axes[0].tag == WGHT);
  CHECK(file.axes[1].tag == ITAL);
  CHECK(file.axes[2].tag == SLNT);
  CHECK(file.axes[0].value == 400.0F);
  CHECK(file.axes[1].value == 0.0F);
  CHECK(file.axes[2].value == 0.0F);
}

TEST_CASE("an axis value given for the face is reported with its OpenType tag")
{
  const auto values = std::array<DWRITE_FONT_AXIS_VALUE, 2>{
      DWRITE_FONT_AXIS_VALUE{.axisTag = DWRITE_FONT_AXIS_TAG_WEIGHT,
                             .value = 700.0F},
      DWRITE_FONT_AXIS_VALUE{.axisTag = DWRITE_FONT_AXIS_TAG_SLANT,
                             .value = -14.0F}};
  const auto file = axesOfVariableFace(values);
  if (runningUnderWine()) {
    REQUIRE(file.axisCount == 0);
    return;
  }
  REQUIRE(file.axisCount == 3);
  CHECK(file.axes[0].tag == WGHT);
  CHECK(file.axes[0].value == 700.0F);
  CHECK(file.axes[1].value == 0.0F);
  CHECK(file.axes[2].tag == SLNT);
  CHECK(file.axes[2].value == -14.0F);
}

TEST_CASE("the DirectWrite enum tags convert to OpenType order")
{
  CHECK(directWriteTagToOpenType(DWRITE_FONT_AXIS_TAG_WEIGHT) == WGHT);
  CHECK(directWriteTagToOpenType(DWRITE_FONT_AXIS_TAG_ITALIC) == ITAL);
  CHECK(directWriteTagToOpenType(DWRITE_FONT_AXIS_TAG_SLANT) == SLNT);
}
