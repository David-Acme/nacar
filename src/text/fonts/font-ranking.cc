#include "text/fonts/font-ranking.hxx"

#include "text/fonts/font-query.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace nacar::text::fonts
{
namespace
{
inline constexpr char SPACE = ' ';
inline constexpr char UPPER_FIRST = 'A';
inline constexpr char UPPER_LAST = 'Z';
inline constexpr char LOWER_FIRST = 'a';
inline constexpr char LOWER_LAST = 'z';
inline constexpr char CASE_OFFSET = 'a' - 'A';
inline constexpr std::size_t SCRIPT_LENGTH = 4;
inline constexpr std::string_view PATH_SEPARATOR = "/";
inline constexpr std::string_view NAME_SEPARATORS = "-._";
inline constexpr std::string_view LOCALE_SEPARATORS = "-_";

char asciiLower(char value)
{
  if (value >= UPPER_FIRST && value <= UPPER_LAST) {
    return static_cast<char>(value + CASE_OFFSET);
  }
  return value;
}

bool isAsciiLetter(char value)
{
  const auto lower = asciiLower(value);
  return lower >= LOWER_FIRST && lower <= LOWER_LAST;
}

bool sameText(std::string_view left, std::string_view right)
{
  return std::ranges::equal(left, right, {}, asciiLower, asciiLower);
}

std::string_view scriptOf(std::string_view locale)
{
  while (!locale.empty()) {
    const auto stop = locale.find_first_of(LOCALE_SEPARATORS);
    const auto subtag = locale.substr(0, stop);
    if (subtag.size() == SCRIPT_LENGTH &&
        std::ranges::all_of(subtag, isAsciiLetter)) {
      return subtag;
    }
    if (stop == std::string_view::npos) {
      break;
    }
    locale.remove_prefix(stop + 1);
  }
  return {};
}

bool localeHit(std::string_view faceLocale, std::string_view wanted)
{
  const auto script = scriptOf(wanted);
  if (!script.empty()) {
    return sameText(scriptOf(faceLocale), script);
  }
  return sameText(languageOf(faceLocale), languageOf(wanted));
}

int weightDistance(std::uint16_t left, std::uint16_t right)
{
  const auto difference = static_cast<int>(left) - static_cast<int>(right);
  return difference < 0 ? -difference : difference;
}
}

std::string familyKeyOfName(std::string_view name)
{
  auto key = std::string{};
  key.reserve(name.size());
  for (const auto character : name) {
    if (character != SPACE) {
      key.push_back(asciiLower(character));
    }
  }
  return key;
}

std::string familyKeyOfPath(std::string_view path)
{
  const auto slash = path.find_last_of(PATH_SEPARATOR);
  auto name = slash == std::string_view::npos ? path : path.substr(slash + 1);
  const auto stop = name.find_first_of(NAME_SEPARATORS);
  if (stop != std::string_view::npos) {
    name = name.substr(0, stop);
  }
  return familyKeyOfName(name);
}

std::string_view languageOf(std::string_view locale)
{
  const auto stop = locale.find_first_of(LOCALE_SEPARATORS);
  return stop == std::string_view::npos ? locale : locale.substr(0, stop);
}

std::size_t bestFace(const std::vector<SystemFace>& faces, const FaceWish& wish)
{
  auto best = NO_FACE;
  auto bestScore = std::tuple<int, int, int>{};
  for (auto index = std::size_t{0}; index < faces.size(); ++index) {
    const auto& face = faces[index];
    if (!wish.family.empty() && face.family != wish.family) {
      continue;
    }
    const auto localeMiss =
        !wish.locale.empty() && !localeHit(face.locale, wish.locale) ? 1 : 0;
    const auto score =
        std::tuple{localeMiss, face.italic != wish.italic ? 1 : 0,
                   weightDistance(face.weight, wish.weight)};
    if (best == NO_FACE || score < bestScore) {
      best = index;
      bestScore = score;
    }
  }
  return best;
}

std::vector<std::size_t> fallbackOrder(FallbackOrderSpec spec)
{
  const auto& faces = spec.faces;
  const auto primaryFamily = spec.primaryFamily;
  const auto locale = spec.locale;
  const auto primary =
      primaryFamily.empty() ? std::string{} : familyKeyOfName(primaryFamily);
  const auto rank = [&](const SystemFace& face) {
    const auto primaryMiss = !primary.empty() && face.family != primary ? 1 : 0;
    const auto localeMiss =
        !locale.empty() && !localeHit(face.locale, locale) ? 1 : 0;
    return primaryMiss * 2 + localeMiss;
  };
  auto order = std::vector<std::size_t>{};
  order.reserve(faces.size());
  for (auto index = std::size_t{0}; index < faces.size(); ++index) {
    order.push_back(index);
  }
  std::ranges::stable_sort(order, {}, [&](std::size_t index) {
    return rank(faces[index]);
  });
  return order;
}

Result<void> fontFileOf(const SystemFace& face, FontFile& out)
{
  if (face.axisCount > MAX_FONT_AXES) {
    return fail(text_errors::TOO_MANY_AXES);
  }
  out = FontFile{.path = face.path,
                 .faceIndex = face.faceIndex,
                 .axisCount = static_cast<std::uint8_t>(face.axisCount),
                 .axes = face.axes};
  return {};
}
}
