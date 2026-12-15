#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/grapheme.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace
{
constexpr std::size_t WALK_LIMIT = 256;

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

template <typename T>
bool failsWith(const nacar::Result<T>& result,
               const nacar::ErrorDefinition& definition)
{
  return !result.has_value() && nacar::is(result.error(), definition);
}

void checkInvalid(std::string_view text)
{
  require(failsWith(nacar::graphemes(text), nacar::text_errors::INVALID_UTF8));
  require(
      failsWith(nacar::graphemeCount(text), nacar::text_errors::INVALID_UTF8));
  require(failsWith(nacar::nextGraphemeBoundary(text, 0),
                    nacar::text_errors::INVALID_UTF8));
  require(failsWith(nacar::previousGraphemeBoundary(text, text.size()),
                    nacar::text_errors::INVALID_UTF8));
}

void checkWalks(std::string_view text, const std::vector<std::size_t>& expected)
{
  auto forward = std::vector<std::size_t>{0};
  for (auto offset = std::size_t{0}; offset < text.size();) {
    const auto next = nacar::nextGraphemeBoundary(text, offset);
    require(next.has_value());
    forward.push_back(*next);
    offset = *next;
  }
  require(forward == expected);

  auto backward = std::vector<std::size_t>{text.size()};
  for (auto offset = text.size(); offset > 0;) {
    const auto previous = nacar::previousGraphemeBoundary(text, offset);
    require(previous.has_value());
    backward.push_back(*previous);
    offset = *previous;
  }
  std::ranges::reverse(backward);
  require(backward == expected);

  for (auto offset = std::size_t{0}; offset <= text.size(); ++offset) {
    const auto isBoundary =
        std::ranges::find(expected, offset) != expected.end();
    if (offset < text.size()) {
      const auto next = nacar::nextGraphemeBoundary(text, offset);
      require(isBoundary ? next.has_value()
                         : failsWith(next, nacar::text_errors::NOT_A_BOUNDARY));
    }
    if (offset > 0) {
      const auto previous = nacar::previousGraphemeBoundary(text, offset);
      require(isBoundary
                  ? previous.has_value()
                  : failsWith(previous, nacar::text_errors::NOT_A_BOUNDARY));
    }
  }
}

void checkValid(std::string_view text)
{
  const auto range = nacar::graphemes(text);
  require(range.has_value());

  auto joined = std::string{};
  auto boundaries = std::vector<std::size_t>{0};
  for (const auto cluster : *range) {
    require(!cluster.empty());
    joined.append(cluster);
    boundaries.push_back(boundaries.back() + cluster.size());
  }
  require(joined == text);

  const auto count = nacar::graphemeCount(text);
  require(count.has_value() && *count == boundaries.size() - 1);

  if (text.size() <= WALK_LIMIT) {
    checkWalks(text, boundaries);
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::string(data, data + size);
  const auto text = std::string_view{bytes};
  if (nacar::isValidUtf8(text)) {
    checkValid(text);
  }
  else {
    checkInvalid(text);
  }
  return 0;
}
