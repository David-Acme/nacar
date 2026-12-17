#include "text/fonts/font-discovery.hxx"

#include "text/fonts/font-backend.hxx"
#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <algorithm>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/utf8.hxx>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacar::text::fonts
{
namespace
{
constexpr char32_t SURROGATE_FIRST = 0xD800;
constexpr char32_t SURROGATE_LAST = 0xDFFF;

bool isKnownSlant(Slant slant)
{
  return slant == Slant::upright || slant == Slant::italic ||
         slant == Slant::oblique;
}

bool isValidCodePoint(char32_t value)
{
  return value <= MAX_CODE_POINT &&
         (value < SURROGATE_FIRST || value > SURROGATE_LAST);
}

Result<void> validateNames(std::string_view family, std::string_view locale)
{
  if (!isValidUtf8(family) || !isValidUtf8(locale)) {
    return fail(text_errors::INVALID_QUERY, "family and locale must be UTF-8");
  }
  return {};
}

Result<void> validateFontQuery(const FontQuery& query, bool requireFamily)
{
  if (query.weight < MIN_WEIGHT || query.weight > MAX_WEIGHT ||
      query.stretch < MIN_STRETCH || query.stretch > MAX_STRETCH ||
      !isKnownSlant(query.slant) || (requireFamily && query.family.empty())) {
    return fail(text_errors::INVALID_QUERY,
                "weight, stretch, slant or family out of range");
  }
  return validateNames(query.family, query.locale);
}

template <typename Query>
void stampRequest(FontFile& file, const Query& query)
{
  file.requestedWeight = query.weight;
  file.requestedSlant = query.slant;
}

Result<void> validateFallbackQuery(const FallbackQuery& query)
{
  if (query.weight < MIN_WEIGHT || query.weight > MAX_WEIGHT ||
      !isKnownSlant(query.slant)) {
    return fail(text_errors::INVALID_QUERY, "weight or slant out of range");
  }
  if (query.codePoints.empty() ||
      query.codePoints.size() > MAX_FALLBACK_CODE_POINTS ||
      !std::ranges::all_of(query.codePoints, isValidCodePoint)) {
    return fail(text_errors::INVALID_QUERY,
                "code points must be 1 to 4096 Unicode scalar values");
  }
  return validateNames(query.primaryFamily, query.locale);
}

CacheQuery viewOf(QueryKind kind, const FontQuery& query)
{
  return CacheQuery{.kind = kind,
                    .family = query.family,
                    .locale = query.locale,
                    .weight = query.weight,
                    .slant = query.slant,
                    .stretch = query.stretch,
                    .codePoints = {}};
}

CacheQuery viewOf(const FallbackQuery& query)
{
  return CacheQuery{.kind = QueryKind::fallback,
                    .family = query.primaryFamily,
                    .locale = query.locale,
                    .weight = query.weight,
                    .slant = query.slant,
                    .stretch = REGULAR_STRETCH,
                    .codePoints = query.codePoints};
}

bool matches(const CacheKey& key, const CacheQuery& query)
{
  return key.kind == query.kind && key.family == query.family &&
         key.locale == query.locale && key.weight == query.weight &&
         key.slant == query.slant && key.stretch == query.stretch &&
         std::ranges::equal(key.codePoints, query.codePoints);
}
}

FontDiscovery::FontDiscovery(std::unique_ptr<FontBackend> backend)
    : backend_(std::move(backend))
{
}

Result<void> FontDiscovery::systemUiFont(const FontQuery& query, FontFile& out)
{
  if (auto valid = validateFontQuery(query, false); !valid) {
    return valid;
  }
  return singleFont(
      SingleFontSpec{.kind = QueryKind::systemUi, .query = query, .out = out});
}

Result<void> FontDiscovery::findFont(const FontQuery& query, FontFile& out)
{
  if (auto valid = validateFontQuery(query, true); !valid) {
    return valid;
  }
  return singleFont(
      SingleFontSpec{.kind = QueryKind::find, .query = query, .out = out});
}

Result<void> FontDiscovery::fallbackFonts(const FallbackQuery& query,
                                          std::vector<FontFile>& out)
{
  if (auto valid = validateFallbackQuery(query); !valid) {
    return valid;
  }
  const auto view = viewOf(query);
  if (const auto* slot = findSlot(view)) {
    out.assign(slot->files.begin(), slot->files.end());
    for (auto& file : out) {
      stampRequest(file, query);
    }
    return {};
  }
  if (auto opened = ensureOpen(); !opened) {
    return opened;
  }
  auto files = std::vector<FontFile>{};
  if (auto found = backend_->fallbackFonts(query, files); !found) {
    return found;
  }
  if (files.empty()) {
    return fail(text_errors::NO_MATCH);
  }
  if (files.size() > MAX_FALLBACK_CANDIDATES) {
    files.resize(MAX_FALLBACK_CANDIDATES);
  }
  store(view, files);
  for (auto& file : files) {
    stampRequest(file, query);
  }
  out = std::move(files);
  return {};
}

Result<void> FontDiscovery::singleFont(SingleFontSpec spec)
{
  const auto view = viewOf(spec.kind, spec.query);
  if (const auto* slot = findSlot(view)) {
    spec.out = slot->files.front();
    stampRequest(spec.out, spec.query);
    return {};
  }
  if (auto opened = ensureOpen(); !opened) {
    return opened;
  }
  auto file = FontFile{};
  auto found = spec.kind == QueryKind::systemUi
                   ? backend_->systemUiFont(spec.query, file)
                   : backend_->findFont(spec.query, file);
  if (!found) {
    return found;
  }
  if (file.path.empty()) {
    return fail(text_errors::NO_MATCH);
  }
  store(view, std::vector<FontFile>{file});
  stampRequest(file, spec.query);
  spec.out = std::move(file);
  return {};
}

const CacheSlot* FontDiscovery::findSlot(const CacheQuery& query) const
{
  const auto found =
      std::ranges::find_if(cache_, [&query](const CacheSlot& slot) {
        return slot.occupied && matches(slot.key, query);
      });
  return found == cache_.end() ? nullptr : &*found;
}

void FontDiscovery::store(const CacheQuery& query, std::vector<FontFile> files)
{
  auto& slot = cache_.at(nextSlot_);
  nextSlot_ = (nextSlot_ + 1) % CACHE_SLOTS;
  slot.occupied = true;
  slot.key =
      CacheKey{.kind = query.kind,
               .family = std::string{query.family},
               .locale = std::string{query.locale},
               .weight = query.weight,
               .slant = query.slant,
               .stretch = query.stretch,
               .codePoints = std::vector<char32_t>{query.codePoints.begin(),
                                                   query.codePoints.end()}};
  slot.files = std::move(files);
}

Result<void> FontDiscovery::ensureOpen()
{
  if (opened_) {
    return {};
  }
  if (auto opened = backend_->open(); !opened) {
    return opened;
  }
  opened_ = true;
  return {};
}
}
