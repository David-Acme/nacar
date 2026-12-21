#include "scratch-directory.hxx"
#include "text/font-face.hxx"
#include "text/fonts/font-drawable.hxx"
#include "text/fonts/font-file-faces.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"
#include "textFileFaceFonts.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <freetype/freetype.h>
#include <freetype/ftsnames.h>
#include <freetype/fttypes.h>
#include <freetype/ttnameid.h>
#include <nacar/base/error/error-definition.hxx>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::is;
using nacar::test_support::ScratchDirectory;
using nacar::test_support::writeFile;
using nacar::text::FontFace;
using nacar::text::fonts::FaceDrawability;
using nacar::text::fonts::FontFileFace;
using nacar::text::fonts::readFontFileFaces;
namespace text_errors = nacar::text_errors;

using Bytes = std::vector<std::byte>;

constexpr auto SFNT_HEADER_BYTES = std::size_t{12};
constexpr auto TABLE_RECORD_BYTES = std::size_t{16};
constexpr auto TABLE_COUNT_OFFSET = std::size_t{4};
constexpr auto RECORD_OFFSET_FIELD = std::size_t{8};
constexpr auto RECORD_LENGTH_FIELD = std::size_t{12};
constexpr auto COLLECTION_HEADER_BYTES = std::size_t{12};
constexpr auto COLLECTION_OFFSET_BYTES = std::size_t{4};
constexpr auto FACE_ALIGNMENT = std::size_t{4};
constexpr auto NAME_ID_FAMILY = std::uint16_t{1};
constexpr auto NAME_ID_POSTSCRIPT = std::uint16_t{6};
constexpr auto SHORT_PREFIX_BYTES = std::size_t{64};

struct ReadBigEndianSpec
{
  const Bytes& bytes;
  std::size_t at = 0;
  std::size_t width = 0;
};

std::uint32_t readBigEndian(ReadBigEndianSpec spec)
{
  const auto [bytes, at, width] = spec;
  auto value = std::uint32_t{0};
  for (auto index = std::size_t{0}; index < width; ++index) {
    value =
        (value << 8U) | std::to_integer<std::uint32_t>(bytes.at(at + index));
  }
  return value;
}

struct WriteBigEndianSpec
{
  Bytes& bytes;
  std::size_t at = 0;
  std::size_t width = 0;
  std::uint32_t value = 0;
};

void writeBigEndian(WriteBigEndianSpec spec)
{
  const auto [bytes, at, width, value] = spec;
  for (auto index = std::size_t{0}; index < width; ++index) {
    const auto shift = static_cast<unsigned int>(8U * (width - 1U - index));
    bytes.at(at + index) = static_cast<std::byte>((value >> shift) & 0xFFU);
  }
}

struct TableData
{
  std::string_view tag;
  Bytes bytes;
};

inline constexpr auto EBDT_VERSION = std::uint32_t{0x00020000U};
inline constexpr auto EBLC_VERSION = std::uint32_t{0x00020000U};
inline constexpr auto SBIT_GLYPHS = std::uint32_t{2};
inline constexpr auto SBIT_ROWS = std::size_t{8};
inline constexpr auto SBIT_SMALL_METRICS_BYTES = std::uint32_t{5};
inline constexpr auto SBIT_GLYPH_BYTES =
    SBIT_SMALL_METRICS_BYTES + static_cast<std::uint32_t>(SBIT_ROWS);
inline constexpr auto SBIT_PPEM = std::uint32_t{8};
inline constexpr auto EBLC_HEADER_BYTES = std::uint32_t{8};
inline constexpr auto BITMAP_SIZE_BYTES = std::uint32_t{48};
inline constexpr auto SBIT_LINE_METRICS_BYTES = std::size_t{12};
inline constexpr auto INDEX_ARRAY_BYTES = std::uint32_t{8};
inline constexpr auto INDEX_SUBTABLE_BYTES =
    std::uint32_t{8} + (SBIT_GLYPHS + 1U) * 4U;
inline constexpr auto EBDT_VERSION_BYTES = std::uint32_t{4};
inline constexpr auto SFNT_SEARCH_RANGE = std::uint32_t{64};
inline constexpr auto HHEA_FIELD_BYTES = std::size_t{30};
inline constexpr auto SBIT_ADVANCE = std::uint32_t{8};
inline constexpr auto HMETRICS = std::uint32_t{2};

struct AppendBigEndianSpec
{
  Bytes& bytes;
  std::size_t width = 0;
  std::uint32_t value = 0;
};

void appendBigEndian(AppendBigEndianSpec spec)
{
  const auto [bytes, width, value] = spec;
  for (auto index = std::size_t{0}; index < width; ++index) {
    const auto shift = static_cast<unsigned int>(8U * (width - 1U - index));
    bytes.push_back(static_cast<std::byte>((value >> shift) & 0xFFU));
  }
}

Bytes sfntOf(const std::vector<TableData>& tables)
{
  auto sfnt = Bytes{};
  appendBigEndian(
      AppendBigEndianSpec{.bytes = sfnt, .width = 4, .value = 0x00010000U});
  const auto count = static_cast<std::uint32_t>(tables.size());
  appendBigEndian(
      AppendBigEndianSpec{.bytes = sfnt, .width = 2, .value = count});
  appendBigEndian(AppendBigEndianSpec{.bytes = sfnt,
                                      .width = 2,
                                      .value = SFNT_SEARCH_RANGE});
  appendBigEndian(AppendBigEndianSpec{.bytes = sfnt, .width = 2, .value = 2});
  appendBigEndian(AppendBigEndianSpec{.bytes = sfnt,
                                      .width = 2,
                                      .value = static_cast<std::uint32_t>(
                                                   TABLE_RECORD_BYTES) *
                                                   count -
                                               SFNT_SEARCH_RANGE});
  const auto start = SFNT_HEADER_BYTES + TABLE_RECORD_BYTES * tables.size();
  auto body = Bytes{};
  for (const auto& table : tables) {
    for (const auto character : table.tag) {
      sfnt.push_back(static_cast<std::byte>(character));
    }
    appendBigEndian(AppendBigEndianSpec{.bytes = sfnt, .width = 4, .value = 0});
    appendBigEndian(AppendBigEndianSpec{.bytes = sfnt,
                                        .width = 4,
                                        .value = static_cast<std::uint32_t>(
                                            start + body.size())});
    appendBigEndian(AppendBigEndianSpec{.bytes = sfnt,
                                        .width = 4,
                                        .value = static_cast<std::uint32_t>(
                                            table.bytes.size())});
    body.insert(body.end(), table.bytes.begin(), table.bytes.end());
    while (body.size() % FACE_ALIGNMENT != 0) {
      body.push_back(std::byte{0});
    }
  }
  sfnt.insert(sfnt.end(), body.begin(), body.end());
  return sfnt;
}

Bytes bitmapOnlyFont()
{
  auto ebdt = Bytes{};
  appendBigEndian(
      AppendBigEndianSpec{.bytes = ebdt, .width = 4, .value = EBDT_VERSION});
  for (auto glyph = std::uint32_t{0}; glyph < SBIT_GLYPHS; ++glyph) {
    ebdt.insert(ebdt.end(), {std::byte{8}, std::byte{8}, std::byte{0},
                             std::byte{8}, std::byte{8}});
    ebdt.insert(ebdt.end(), SBIT_ROWS, std::byte{0xFF});
  }
  auto eblc = Bytes{};
  appendBigEndian(
      AppendBigEndianSpec{.bytes = eblc, .width = 4, .value = EBLC_VERSION});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc, .width = 4, .value = 1});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = eblc,
                          .width = 4,
                          .value = EBLC_HEADER_BYTES + BITMAP_SIZE_BYTES});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = eblc,
                          .width = 4,
                          .value = INDEX_ARRAY_BYTES + INDEX_SUBTABLE_BYTES});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc, .width = 4, .value = 1});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc, .width = 4, .value = 0});
  eblc.insert(eblc.end(), 2 * SBIT_LINE_METRICS_BYTES, std::byte{0});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc, .width = 2, .value = 0});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = eblc, .width = 2, .value = SBIT_GLYPHS - 1});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = eblc, .width = 1, .value = SBIT_PPEM});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = eblc, .width = 1, .value = SBIT_PPEM});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc, .width = 1, .value = 1});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc, .width = 1, .value = 1});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc, .width = 2, .value = 0});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = eblc, .width = 2, .value = SBIT_GLYPHS - 1});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc,
                                      .width = 4,
                                      .value = INDEX_ARRAY_BYTES});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc, .width = 2, .value = 1});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc, .width = 2, .value = 1});
  appendBigEndian(AppendBigEndianSpec{.bytes = eblc,
                                      .width = 4,
                                      .value = EBDT_VERSION_BYTES});
  for (auto glyph = std::uint32_t{0}; glyph <= SBIT_GLYPHS; ++glyph) {
    appendBigEndian(AppendBigEndianSpec{.bytes = eblc,
                                        .width = 4,
                                        .value = glyph * SBIT_GLYPH_BYTES});
  }
  auto head = Bytes{};
  appendBigEndian(
      AppendBigEndianSpec{.bytes = head, .width = 4, .value = 0x00010000U});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = head, .width = 4, .value = 0x00010000U});
  appendBigEndian(AppendBigEndianSpec{.bytes = head, .width = 4, .value = 0});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = head, .width = 4, .value = 0x5F0F3CF5U});
  appendBigEndian(AppendBigEndianSpec{.bytes = head, .width = 2, .value = 0});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = head, .width = 2, .value = 1000});
  head.insert(head.end(), 24, std::byte{0});
  appendBigEndian(AppendBigEndianSpec{.bytes = head, .width = 2, .value = 0});
  appendBigEndian(AppendBigEndianSpec{.bytes = head, .width = 2, .value = 0});
  appendBigEndian(AppendBigEndianSpec{.bytes = head, .width = 2, .value = 0});
  appendBigEndian(AppendBigEndianSpec{.bytes = head, .width = 2, .value = 0});
  appendBigEndian(AppendBigEndianSpec{.bytes = head, .width = 2, .value = 0});
  auto hhea = Bytes{};
  appendBigEndian(
      AppendBigEndianSpec{.bytes = hhea, .width = 4, .value = 0x00010000U});
  hhea.insert(hhea.end(), HHEA_FIELD_BYTES, std::byte{0});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = hhea, .width = 2, .value = HMETRICS});
  auto hmtx = Bytes{};
  for (auto metric = std::uint32_t{0}; metric < HMETRICS; ++metric) {
    appendBigEndian(
        AppendBigEndianSpec{.bytes = hmtx, .width = 2, .value = SBIT_ADVANCE});
    appendBigEndian(AppendBigEndianSpec{.bytes = hmtx, .width = 2, .value = 0});
  }
  auto maxp = Bytes{};
  appendBigEndian(
      AppendBigEndianSpec{.bytes = maxp, .width = 4, .value = 0x00005000U});
  appendBigEndian(
      AppendBigEndianSpec{.bytes = maxp, .width = 2, .value = SBIT_GLYPHS});
  return sfntOf({TableData{.tag = "EBDT", .bytes = std::move(ebdt)},
                 TableData{.tag = "EBLC", .bytes = std::move(eblc)},
                 TableData{.tag = "head", .bytes = std::move(head)},
                 TableData{.tag = "hhea", .bytes = std::move(hhea)},
                 TableData{.tag = "hmtx", .bytes = std::move(hmtx)},
                 TableData{.tag = "maxp", .bytes = std::move(maxp)}});
}

std::string textOf(const Bytes& bytes)
{
  auto text = std::string{};
  text.reserve(bytes.size());
  for (const auto byte : bytes) {
    text.push_back(static_cast<char>(std::to_integer<unsigned char>(byte)));
  }
  return text;
}

Bytes testFontBytes()
{
  for (const auto& file : nacar::test::textFileFaceFonts()) {
    if (file.name == "nacar-test-sans.ttf") {
      const auto bytes = std::as_bytes(file.bytes);
      return Bytes{bytes.begin(), bytes.end()};
    }
  }
  return {};
}

std::size_t recordOf(const Bytes& sfnt, std::string_view tag)
{
  const auto tables = readBigEndian(
      ReadBigEndianSpec{.bytes = sfnt, .at = TABLE_COUNT_OFFSET, .width = 2});
  for (auto table = std::size_t{0}; table < tables; ++table) {
    const auto at = SFNT_HEADER_BYTES + table * TABLE_RECORD_BYTES;
    if (textOf(Bytes{sfnt.begin() + static_cast<std::ptrdiff_t>(at),
                     sfnt.begin() + static_cast<std::ptrdiff_t>(at + 4)}) ==
        tag) {
      return at;
    }
  }
  return std::string::npos;
}

struct WithRenamedTableSpec
{
  Bytes sfnt;
  std::string_view from;
  std::string_view to;
};

Bytes withRenamedTable(const WithRenamedTableSpec& spec)
{
  auto [sfnt, from, to] = spec;
  const auto at = recordOf(sfnt, from);
  REQUIRE(at != std::string::npos);
  for (auto index = std::size_t{0}; index < 4; ++index) {
    sfnt.at(at + index) = static_cast<std::byte>(to[index]);
  }
  return sfnt;
}

struct WithRenamedPostScriptNameSpec
{
  Bytes sfnt;
  const std::string& from;
  const std::string& to;
};

Bytes withRenamedPostScriptName(const WithRenamedPostScriptNameSpec& spec)
{
  auto sfnt = spec.sfnt;
  const auto& from = spec.from;
  const auto& to = spec.to;
  REQUIRE(from.size() == to.size());
  auto replaced = std::size_t{0};
  const auto replaceAll = [&sfnt, &replaced](const Bytes& pattern,
                                             const Bytes& value) {
    for (auto at = std::size_t{0}; at + pattern.size() <= sfnt.size(); ++at) {
      if (std::ranges::equal(pattern,
                             std::span{sfnt}.subspan(at, pattern.size()))) {
        std::ranges::copy(value,
                          sfnt.begin() + static_cast<std::ptrdiff_t>(at));
        ++replaced;
      }
    }
  };
  auto ascii = Bytes{};
  auto asciiRenamed = Bytes{};
  auto utf16 = Bytes{};
  auto utf16Renamed = Bytes{};
  for (auto index = std::size_t{0}; index < from.size(); ++index) {
    ascii.push_back(static_cast<std::byte>(from[index]));
    asciiRenamed.push_back(static_cast<std::byte>(to[index]));
    utf16.push_back(std::byte{0});
    utf16.push_back(static_cast<std::byte>(from[index]));
    utf16Renamed.push_back(std::byte{0});
    utf16Renamed.push_back(static_cast<std::byte>(to[index]));
  }
  replaceAll(utf16, utf16Renamed);
  replaceAll(ascii, asciiRenamed);
  REQUIRE(replaced > 0);
  return sfnt;
}

Bytes collectionOf(const std::vector<Bytes>& faces)
{
  auto collection =
      Bytes(COLLECTION_HEADER_BYTES + COLLECTION_OFFSET_BYTES * faces.size(),
            std::byte{0});
  const auto tag = std::array<std::byte, 4>{std::byte{'t'}, std::byte{'t'},
                                            std::byte{'c'}, std::byte{'f'}};
  std::ranges::copy(tag, collection.begin());
  writeBigEndian(WriteBigEndianSpec{.bytes = collection,
                                    .at = 4,
                                    .width = 4,
                                    .value = 0x00010000U});
  writeBigEndian(
      WriteBigEndianSpec{.bytes = collection,
                         .at = 8,
                         .width = 4,
                         .value = static_cast<std::uint32_t>(faces.size())});
  for (auto index = std::size_t{0}; index < faces.size(); ++index) {
    const auto base = collection.size();
    writeBigEndian(
        WriteBigEndianSpec{.bytes = collection,
                           .at = COLLECTION_HEADER_BYTES +
                                 COLLECTION_OFFSET_BYTES * index,
                           .width = 4,
                           .value = static_cast<std::uint32_t>(base)});
    auto copy = faces[index];
    const auto tables = readBigEndian(
        ReadBigEndianSpec{.bytes = copy, .at = TABLE_COUNT_OFFSET, .width = 2});
    for (auto table = std::size_t{0}; table < tables; ++table) {
      const auto at = SFNT_HEADER_BYTES + table * TABLE_RECORD_BYTES;
      const auto offset =
          readBigEndian(ReadBigEndianSpec{.bytes = copy,
                                          .at = at + RECORD_OFFSET_FIELD,
                                          .width = 4});
      writeBigEndian(
          WriteBigEndianSpec{.bytes = copy,
                             .at = at + RECORD_OFFSET_FIELD,
                             .width = 4,
                             .value =
                                 offset + static_cast<std::uint32_t>(base)});
    }
    collection.insert(collection.end(), copy.begin(), copy.end());
    while (collection.size() % FACE_ALIGNMENT != 0) {
      collection.push_back(std::byte{0});
    }
  }
  return collection;
}

std::string freeTypeNameOf(const std::filesystem::path& file,
                           std::uint16_t nameId)
{
  auto library = FT_Library{nullptr};
  REQUIRE(FT_Init_FreeType(&library) == 0);
  auto face = FT_Face{nullptr};
  REQUIRE(FT_New_Face(library, file.string().c_str(), 0, &face) == 0);
  auto name = std::string{};
  const auto count = FT_Get_Sfnt_Name_Count(face);
  for (auto index = FT_UInt{0}; index < count && name.empty(); ++index) {
    auto entry = FT_SfntName{};
    REQUIRE(FT_Get_Sfnt_Name(face, index, &entry) == 0);
    if (entry.name_id != nameId || entry.string == nullptr) {
      continue;
    }
    const auto unit = entry.platform_id == TT_PLATFORM_MICROSOFT ? 2U : 1U;
    for (auto at = FT_UInt{0}; at + unit <= entry.string_len; at += unit) {
      name.push_back(static_cast<char>(entry.string[at + unit - 1]));
    }
  }
  FT_Done_Face(face);
  FT_Done_FreeType(library);
  REQUIRE(!name.empty());
  return name;
}

std::vector<FontFileFace> facesOfFile(const std::filesystem::path& file)
{
  const auto faces = readFontFileFaces(file.string());
  REQUIRE(faces.has_value());
  return *faces;
}

struct RequireNamesExactlySpec
{
  const std::vector<FontFileFace>& faces;
  std::size_t index = 0;
  const std::string& name;
};

void requireNamesExactly(RequireNamesExactlySpec spec)
{
  const auto [faces, index, name] = spec;
  REQUIRE(index < faces.size());
  CHECK(faces[index].postScriptNames == std::vector<std::string>{name});
}
}

TEST_CASE("the name ID 6 that the reader lists matches FreeType's name")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "single.ttf";
  writeFile(file, textOf(testFontBytes()));
  const auto faces = facesOfFile(file);
  REQUIRE(faces.size() == 1);
  requireNamesExactly(
      RequireNamesExactlySpec{.faces = faces,
                              .index = 0,
                              .name =
                                  freeTypeNameOf(file, NAME_ID_POSTSCRIPT)});
}

TEST_CASE("the test font file is drawable and a face past its last is not")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "single.ttf";
  writeFile(file, textOf(testFontBytes()));
  auto drawability = FaceDrawability{};
  const auto first = drawability.drawable(file.string(), 0);
  REQUIRE(first.has_value());
  CHECK(*first);
  const auto past = drawability.drawable(file.string(), 1);
  REQUIRE(past.has_value());
  CHECK_FALSE(*past);
}

TEST_CASE(
    "a face reports its FreeType family, and a face past its last has none")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "single.ttf";
  writeFile(file, textOf(testFontBytes()));
  auto drawability = FaceDrawability{};
  const auto family = drawability.familyName(file.string(), 0);
  REQUIRE(family.has_value());
  CHECK(*family == freeTypeNameOf(file, NAME_ID_FAMILY));
  CHECK_FALSE(drawability.familyName(file.string(), 1).has_value());
}

TEST_CASE("each face of a collection lists its own name and index")
{
  const auto font = testFontBytes();
  auto scratch = ScratchDirectory{};
  const auto single = scratch.path() / "single.ttf";
  writeFile(single, textOf(font));
  const auto psName = freeTypeNameOf(single, NAME_ID_POSTSCRIPT);
  const auto renamed = std::string{"Zoo"} + psName.substr(3);
  REQUIRE(renamed.size() == psName.size());
  const auto file = scratch.path() / "collection.ttc";
  writeFile(file, textOf(collectionOf({
                      font,
                      withRenamedPostScriptName(
                          WithRenamedPostScriptNameSpec{.sfnt = font,
                                                        .from = psName,
                                                        .to = renamed}),
                      font,
                  })));
  const auto faces = facesOfFile(file);
  REQUIRE(faces.size() == 3);
  requireNamesExactly(
      RequireNamesExactlySpec{.faces = faces, .index = 0, .name = psName});
  requireNamesExactly(
      RequireNamesExactlySpec{.faces = faces, .index = 1, .name = renamed});
  requireNamesExactly(
      RequireNamesExactlySpec{.faces = faces, .index = 2, .name = psName});
}

TEST_CASE("a face whose glyf table is renamed is not drawable")
{
  const auto font = testFontBytes();
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "collection.ttc";
  writeFile(file, textOf(collectionOf({
                      font,
                      withRenamedTable(WithRenamedTableSpec{.sfnt = font,
                                                            .from = "glyf",
                                                            .to = "gxyf"}),
                  })));
  auto drawability = FaceDrawability{};
  const auto intact = drawability.drawable(file.string(), 0);
  REQUIRE(intact.has_value());
  CHECK(*intact);
  const auto renamed = drawability.drawable(file.string(), 1);
  REQUIRE(renamed.has_value());
  CHECK_FALSE(*renamed);
}

TEST_CASE("an empty file is an error")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "empty.ttf";
  writeFile(file, std::string_view{});
  const auto faces = readFontFileFaces(file.string());
  REQUIRE_FALSE(faces.has_value());
  CHECK(is(faces.error(), text_errors::NO_FACES));
}

TEST_CASE("a file cut short of its table directory is an error")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "short.ttf";
  const auto font = testFontBytes();
  writeFile(file, textOf(Bytes{font.begin(),
                               font.begin() + static_cast<std::ptrdiff_t>(
                                                  SHORT_PREFIX_BYTES)}));
  const auto faces = readFontFileFaces(file.string());
  REQUIRE_FALSE(faces.has_value());
  CHECK(is(faces.error(), text_errors::NO_FACES));
}

TEST_CASE("a file that is not a font is an error")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "text.ttf";
  writeFile(file, std::string_view{"not a font, just some plain text"});
  const auto faces = readFontFileFaces(file.string());
  REQUIRE_FALSE(faces.has_value());
  CHECK(is(faces.error(), text_errors::NO_FACES));
}

TEST_CASE("a file that does not exist is unreadable")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "missing.ttf";
  const auto faces = readFontFileFaces(file.string());
  REQUIRE_FALSE(faces.has_value());
  CHECK(is(faces.error(), text_errors::FILE_UNREADABLE));
}

TEST_CASE("a font cut inside its last table is drawable only if FontFace "
          "loads it")
{
  const auto font = testFontBytes();
  auto lastEnd = std::size_t{0};
  auto lastAt = std::size_t{0};
  const auto tables = readBigEndian(
      ReadBigEndianSpec{.bytes = font, .at = TABLE_COUNT_OFFSET, .width = 2});
  for (auto table = std::size_t{0}; table < tables; ++table) {
    const auto at = SFNT_HEADER_BYTES + table * TABLE_RECORD_BYTES;
    const auto end =
        readBigEndian(ReadBigEndianSpec{.bytes = font,
                                        .at = at + RECORD_OFFSET_FIELD,
                                        .width = 4}) +
        readBigEndian(ReadBigEndianSpec{.bytes = font,
                                        .at = at + RECORD_LENGTH_FIELD,
                                        .width = 4});
    if (end > lastEnd) {
      lastEnd = end;
      lastAt = at;
    }
  }
  const auto cut =
      readBigEndian(ReadBigEndianSpec{.bytes = font,
                                      .at = lastAt + RECORD_OFFSET_FIELD,
                                      .width = 4}) +
      readBigEndian(ReadBigEndianSpec{.bytes = font,
                                      .at = lastAt + RECORD_LENGTH_FIELD,
                                      .width = 4}) /
          2;
  auto truncated = font;
  truncated.resize(cut);
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "truncated.ttf";
  writeFile(file, textOf(truncated));
  auto drawability = FaceDrawability{};
  const auto drawable = drawability.drawable(file.string(), 0);
  REQUIRE(drawable.has_value());
  const auto face = FontFace::load(truncated, nacar::text::fonts::FontFile{});
  const auto implied = !*drawable || face.has_value();
  CHECK(implied);
}

TEST_CASE("a bitmap-only sfnt is drawable through its uncompressed strikes")
{
  auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "bitmap-only.ttf";
  writeFile(file, textOf(bitmapOnlyFont()));
  REQUIRE(facesOfFile(file).size() == 1);
  auto drawability = FaceDrawability{};
  const auto drawable = drawability.drawable(file.string(), 0);
  REQUIRE(drawable.has_value());
  CHECK(*drawable);
}
