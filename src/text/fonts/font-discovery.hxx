#pragma once

#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-query.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::text::fonts
{
inline constexpr std::size_t CACHE_SLOTS = 16;

enum class QueryKind : std::uint8_t
{
  systemUi,
  find,
  fallback
};

struct CacheKey
{
  QueryKind kind = QueryKind::systemUi;
  std::string family;
  std::string locale;
  std::uint16_t weight = 0;
  Slant slant = Slant::upright;
  std::uint16_t stretch = 0;
  std::vector<char32_t> codePoints;
};

struct CacheQuery
{
  QueryKind kind = QueryKind::systemUi;
  std::string_view family;
  std::string_view locale;
  std::uint16_t weight = 0;
  Slant slant = Slant::upright;
  std::uint16_t stretch = 0;
  std::span<const char32_t> codePoints;
};

struct CacheSlot
{
  bool occupied = false;
  CacheKey key;
  std::vector<FontFile> files;
};

class FontDiscovery
{
public:
  explicit FontDiscovery(std::unique_ptr<FontBackend> backend);

  Result<void> systemUiFont(const FontQuery& query, FontFile& out);
  Result<void> findFont(const FontQuery& query, FontFile& out);
  Result<void> fallbackFonts(const FallbackQuery& query,
                             std::vector<FontFile>& out);

private:
  struct SingleFontSpec
  {
    QueryKind kind;
    const FontQuery& query;
    FontFile& out;
  };

  Result<void> singleFont(SingleFontSpec spec);
  const CacheSlot* findSlot(const CacheQuery& query) const;
  void store(const CacheQuery& query, std::vector<FontFile> files);
  Result<void> ensureOpen();

  std::unique_ptr<FontBackend> backend_;
  bool opened_ = false;
  std::array<CacheSlot, CACHE_SLOTS> cache_{};
  std::size_t nextSlot_ = 0;
};
}
