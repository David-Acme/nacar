#include "text/font-face.hxx"

#include "text/font-errors.hxx"
#include "text/fonts/font-query.hxx"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <freetype/freetype.h>
#include <freetype/ftmm.h>
#include <freetype/fttypes.h>
#include <harfbuzz/hb-ot.h>
#include <harfbuzz/hb.h>
#include <limits>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::text
{
namespace
{
constexpr auto MAX_DATA_BYTES =
    std::uint64_t{std::numeric_limits<std::int32_t>::max()};
constexpr double SCALE_PER_PIXEL = 64.0;
constexpr double MAX_FONT_SIZE_PX = 4096.0;
constexpr double FIXED_ONE = 65536.0;
constexpr std::uint32_t WGHT_TAG = 0x77676874;
constexpr std::uint32_t ITAL_TAG = 0x6974616C;
constexpr std::uint32_t SLNT_TAG = 0x736C6E74;
constexpr double ITALIC_ON = 1.0;
constexpr double OBLIQUE_SLANT_DEGREES = -14.0;

struct HarfBuzzBlobDeleter
{
  void operator()(hb_blob_t* blob) const noexcept { hb_blob_destroy(blob); }
};

struct HarfBuzzFaceDeleter
{
  void operator()(hb_face_t* face) const noexcept { hb_face_destroy(face); }
};

struct FreeTypeMastersDeleter
{
  FT_Library library = nullptr;

  void operator()(FT_MM_Var* masters) const noexcept
  {
    FT_Done_MM_Var(library, masters);
  }
};

using HarfBuzzBlobHandle = std::unique_ptr<hb_blob_t, HarfBuzzBlobDeleter>;
using HarfBuzzFaceHandle = std::unique_ptr<hb_face_t, HarfBuzzFaceDeleter>;
using FreeTypeMastersHandle =
    std::unique_ptr<FT_MM_Var, FreeTypeMastersDeleter>;

const char* asChars(std::span<const std::byte> bytes)
{
  return std::bit_cast<const char*>(bytes.data());
}

const FT_Byte* asFtBytes(std::span<const std::byte> bytes)
{
  return std::bit_cast<const FT_Byte*>(bytes.data());
}

struct VariationTarget
{
  FT_Library library;
  FT_Face face;
  hb_font_t* font;
  const fonts::FontFile& file;
};

std::optional<std::size_t> axisPosition(const FT_MM_Var* masters,
                                        std::uint32_t tag)
{
  for (auto index = std::size_t{0}; index < masters->num_axis; ++index) {
    if (masters->axis[index].tag == tag) {
      return index;
    }
  }
  return std::nullopt;
}

Result<void> validateAxes(const FT_MM_Var* masters, const fonts::FontFile& file)
{
  const auto axes = std::span{file.axes}.first(file.axisCount);
  for (auto index = std::size_t{0}; index < axes.size(); ++index) {
    const auto& requested = axes[index];
    if (!std::isfinite(requested.value)) {
      return fail(font_errors::INVALID_AXIS_VALUE);
    }
    if (!axisPosition(masters, requested.tag)) {
      return fail(font_errors::UNKNOWN_AXIS);
    }
    for (auto earlier = std::size_t{0}; earlier < index; ++earlier) {
      if (axes[earlier].tag == requested.tag) {
        return fail(font_errors::DUPLICATE_AXIS);
      }
    }
  }
  return {};
}

Result<void> applyNamedInstance(const VariationTarget& target)
{
  if (target.file.namedInstance == 0) {
    return {};
  }
  if (FT_Set_Named_Instance(target.face, target.file.namedInstance) != 0) {
    return fail(font_errors::VARIATION_FAILED);
  }
  hb_font_set_var_named_instance(target.font, target.file.namedInstance - 1U);
  return {};
}

bool hasAxis(const FT_MM_Var* masters, std::uint32_t tag)
{
  return axisPosition(masters, tag).has_value();
}

bool isExplicit(std::span<const fonts::FontAxisValue> axes, std::uint32_t tag)
{
  return std::ranges::any_of(axes, [tag](const fonts::FontAxisValue& axis) {
    return axis.tag == tag;
  });
}

std::vector<fonts::FontAxisValue> requestedAxes(const FT_MM_Var* masters,
                                                const fonts::FontFile& file)
{
  const auto explicitAxes = std::span{file.axes}.first(file.axisCount);
  auto axes = std::vector<fonts::FontAxisValue>(explicitAxes.begin(),
                                                explicitAxes.end());
  if (file.namedInstance != 0) {
    return axes;
  }
  const auto addDefault = [&axes, masters, explicitAxes](std::uint32_t tag,
                                                         double value) {
    if (hasAxis(masters, tag) && !isExplicit(explicitAxes, tag)) {
      axes.push_back(
          fonts::FontAxisValue{.tag = tag, .value = static_cast<float>(value)});
    }
  };
  if (file.requestedWeight != 0) {
    addDefault(WGHT_TAG, file.requestedWeight);
  }
  if (file.requestedSlant == fonts::Slant::italic &&
      hasAxis(masters, ITAL_TAG)) {
    addDefault(ITAL_TAG, ITALIC_ON);
  }
  else if (file.requestedSlant != fonts::Slant::upright) {
    addDefault(SLNT_TAG, OBLIQUE_SLANT_DEGREES);
  }
  return axes;
}

Result<void> applyAxisValues(const VariationTarget& target)
{
  if (!FT_HAS_MULTIPLE_MASTERS(target.face)) {
    if (target.file.axisCount != 0) {
      return fail(font_errors::UNKNOWN_AXIS);
    }
    return {};
  }
  auto* mastersRaw = static_cast<FT_MM_Var*>(nullptr);
  if (FT_Get_MM_Var(target.face, &mastersRaw) != 0) {
    return fail(font_errors::VARIATION_FAILED);
  }
  const auto masters =
      FreeTypeMastersHandle{mastersRaw,
                            FreeTypeMastersDeleter{.library = target.library}};
  if (auto valid = validateAxes(masters.get(), target.file); !valid) {
    return valid;
  }
  const auto axes = requestedAxes(masters.get(), target.file);
  if (axes.empty()) {
    return {};
  }

  const auto count = masters->num_axis;
  auto coordinates = std::vector<FT_Fixed>(count);
  if (FT_Get_Var_Design_Coordinates(target.face, count, coordinates.data()) !=
      0) {
    return fail(font_errors::VARIATION_FAILED);
  }

  auto variations = std::vector<hb_variation_t>(axes.size());
  for (auto index = std::size_t{0}; index < axes.size(); ++index) {
    const auto& requested = axes[index];
    const auto found = axisPosition(masters.get(), requested.tag);
    if (!found) {
      return fail(font_errors::UNKNOWN_AXIS);
    }
    const auto position = *found;
    const auto& axis = masters->axis[position];
    const auto clamped =
        std::clamp(static_cast<double>(requested.value),
                   static_cast<double>(axis.minimum) / FIXED_ONE,
                   static_cast<double>(axis.maximum) / FIXED_ONE);
    coordinates[position] =
        static_cast<FT_Fixed>(std::lround(clamped * FIXED_ONE));
    variations[index] =
        hb_variation_t{.tag = requested.tag,
                       .value = static_cast<float>(
                           static_cast<double>(coordinates[position]) /
                           FIXED_ONE)};
  }

  if (FT_Set_Var_Design_Coordinates(target.face, count, coordinates.data()) !=
      0) {
    return fail(font_errors::VARIATION_FAILED);
  }
  hb_font_set_variations(target.font, variations.data(),
                         static_cast<unsigned int>(variations.size()));
  return {};
}
}

void FreeTypeLibraryDeleter::operator()(FT_Library library) const noexcept
{
  FT_Done_FreeType(library);
}

void FreeTypeFaceDeleter::operator()(FT_Face face) const noexcept
{
  FT_Done_Face(face);
}

void HarfBuzzFontDeleter::operator()(hb_font_t* font) const noexcept
{
  hb_font_destroy(font);
}

Result<FontFace> FontFace::load(std::span<const std::byte> bytes,
                                const fonts::FontFile& file)
{
  if (bytes.empty()) {
    return fail(font_errors::EMPTY_DATA);
  }
  if (static_cast<std::uint64_t>(bytes.size()) > MAX_DATA_BYTES) {
    return fail(font_errors::DATA_TOO_LARGE);
  }

  const auto blob = HarfBuzzBlobHandle(
      hb_blob_create(asChars(bytes), static_cast<unsigned int>(bytes.size()),
                     HB_MEMORY_MODE_READONLY, nullptr, nullptr));
  const auto faces = hb_face_count(blob.get());
  if (faces == 0) {
    return fail(font_errors::NOT_A_FONT);
  }
  if (file.faceIndex > fonts::FACE_INDEX_MASK || file.faceIndex >= faces) {
    return fail(font_errors::FACE_INDEX_OUT_OF_RANGE);
  }
  if (file.axisCount > fonts::MAX_FONT_AXES) {
    return fail(font_errors::TOO_MANY_AXES);
  }

  const auto hbFace =
      HarfBuzzFaceHandle(hb_face_create(blob.get(), file.faceIndex));
  if (file.namedInstance > hb_ot_var_get_named_instance_count(hbFace.get())) {
    return fail(font_errors::NAMED_INSTANCE_OUT_OF_RANGE);
  }

  FT_Library library = nullptr;
  if (FT_Init_FreeType(&library) != 0) {
    return fail(font_errors::LIBRARY_INIT_FAILED);
  }
  auto libraryHandle = FreeTypeLibraryHandle(library);

  FT_Face face = nullptr;
  if (FT_New_Memory_Face(library, asFtBytes(bytes),
                         static_cast<FT_Long>(bytes.size()),
                         static_cast<FT_Long>(file.faceIndex), &face) != 0) {
    return fail(font_errors::NOT_A_FONT);
  }
  auto faceHandle = FreeTypeFaceHandle(face);

  auto fontHandle = HarfBuzzFontHandle(hb_font_create(hbFace.get()));
  const auto target = VariationTarget{.library = library,
                                      .face = face,
                                      .font = fontHandle.get(),
                                      .file = file};
  if (auto named = applyNamedInstance(target); !named) {
    return tl::unexpected(named.error());
  }
  if (auto axes = applyAxisValues(target); !axes) {
    return tl::unexpected(axes.error());
  }

  return FontFace{FontHandles{.library = std::move(libraryHandle),
                              .face = std::move(faceHandle),
                              .font = std::move(fontHandle)}};
}

FontFace::FontFace(FontHandles handles) noexcept : handles_(std::move(handles))
{
}

FontFace::FontFace(FontFace&& other) noexcept
    : handles_(std::move(other.handles_))
{
}

FontFace& FontFace::operator=(FontFace&& other) noexcept
{
  if (this != &other) {
    handles_.font.reset();
    handles_.face.reset();
    handles_.library.reset();
    handles_ = std::move(other.handles_);
  }
  return *this;
}

FontFace::~FontFace() = default;

FontMetrics FontFace::metrics() const
{
  const auto* face = handles_.face.get();
  return FontMetrics{.unitsPerEm = face->units_per_EM,
                     .ascender = face->ascender,
                     .descender = face->descender,
                     .lineGap =
                         face->height - (face->ascender - face->descender),
                     .glyphCount =
                         static_cast<std::uint32_t>(face->num_glyphs)};
}

hb_font_t* FontFace::harfBuzzFont() const noexcept
{
  return handles_.font.get();
}

FT_Face FontFace::freeTypeFace() const noexcept
{
  return handles_.face.get();
}

Result<std::int32_t> fontScaleFromPixels(double sizePx)
{
  const auto scaled = sizePx * SCALE_PER_PIXEL;
  if (!std::isfinite(scaled) || scaled < 1.0 ||
      scaled > MAX_FONT_SIZE_PX * SCALE_PER_PIXEL) {
    return fail(font_errors::INVALID_SIZE);
  }
  return static_cast<std::int32_t>(std::lround(scaled));
}
}
