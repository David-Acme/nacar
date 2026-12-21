#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/grapheme.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <nacar/base/text/utf8.hxx>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

using Catch::Generators::from_range;

namespace
{
static_assert(std::ranges::forward_range<nacar::GraphemeRange>);
static_assert(std::forward_iterator<nacar::GraphemeRange::Iterator>);

constexpr std::array<std::string_view, 6> INVALID_TEXTS{
    "\xC0\x80", "\xED\xA0\x80", "\xE2\x82", "\xF4\x90\x80\x80", "\x80", "a\xFF",
};

std::string textOf(std::initializer_list<char32_t> values)
{
  auto text = std::string{};
  for (const auto value : values) {
    REQUIRE(nacar::appendUtf8(text, value).has_value());
  }
  return text;
}

std::vector<std::string> clustersOf(std::string_view text)
{
  auto clusters = std::vector<std::string>{};
  const auto range = nacar::graphemes(text);
  REQUIRE(range.has_value());
  for (const auto cluster : *range) {
    clusters.emplace_back(cluster);
  }
  return clusters;
}

template <typename T>
bool failsWith(const nacar::Result<T>& result,
               const nacar::ErrorDefinition& definition)
{
  return !result.has_value() && nacar::is(result.error(), definition);
}

std::vector<std::size_t> offsetsOf(const std::vector<std::string>& clusters)
{
  auto offsets = std::vector<std::size_t>{0};
  for (const auto& cluster : clusters) {
    offsets.push_back(offsets.back() + cluster.size());
  }
  return offsets;
}
}

TEST_CASE("graphemes of the empty text is an empty range")
{
  const auto range = nacar::graphemes(std::string_view{});

  REQUIRE(range.has_value());
  CHECK(std::ranges::begin(*range) == std::ranges::end(*range));
  CHECK(clustersOf(std::string_view{}).empty());
}

TEST_CASE("graphemeCount of the empty text is zero")
{
  CHECK(nacar::graphemeCount(std::string_view{}) == 0);
}

TEST_CASE("graphemes gives one cluster per byte of ASCII text")
{
  CHECK(clustersOf("abc") == std::vector<std::string>{"a", "b", "c"});
}

TEST_CASE("graphemes keeps CRLF together as one cluster")
{
  CHECK(clustersOf("\r\n") == std::vector<std::string>{"\r\n"});
}

TEST_CASE("graphemes breaks after CRLF and before the text that follows")
{
  CHECK(clustersOf("\r\na") == std::vector<std::string>{"\r\n", "a"});
}

TEST_CASE("graphemes breaks between a lone CR and a lone LF")
{
  CHECK(clustersOf("\r\r") == std::vector<std::string>{"\r", "\r"});
}

TEST_CASE("graphemes keeps a combining mark with its base letter")
{
  const auto text = textOf({'e', 0x0301, 'x'});

  CHECK(clustersOf(text) ==
        std::vector<std::string>{textOf({'e', 0x0301}), "x"});
}

TEST_CASE("graphemes keeps a Hangul L V T sequence in one cluster")
{
  const auto text = textOf({0x1100, 0x1161, 0x11A8});

  CHECK(clustersOf(text) == std::vector<std::string>{text});
}

TEST_CASE("graphemes breaks between two Hangul LV syllables")
{
  const auto text = textOf({0xAC00, 0xAC00});

  CHECK(clustersOf(text) ==
        std::vector<std::string>{textOf({0xAC00}), textOf({0xAC00})});
}

TEST_CASE("graphemes keeps a Hangul LV syllable with a following T jamo")
{
  const auto text = textOf({0xAC00, 0x11A8});

  CHECK(clustersOf(text) == std::vector<std::string>{text});
}

TEST_CASE("graphemes pairs regional indicators into flags")
{
  const auto flag = textOf({0x1F1FA, 0x1F1F8});
  const auto germany = textOf({0x1F1E9, 0x1F1EA});

  CHECK(clustersOf(flag) == std::vector<std::string>{flag});
  CHECK(clustersOf(flag + germany) == std::vector<std::string>{flag, germany});
}

TEST_CASE("graphemes ends the cluster after the last regional indicator of an "
          "odd run")
{
  const auto flag = textOf({0x1F1FA, 0x1F1F8});
  const auto lone = textOf({0x1F1E9});

  CHECK(clustersOf(flag + lone) == std::vector<std::string>{flag, lone});
}

TEST_CASE("graphemes keeps an emoji ZWJ sequence in one cluster")
{
  const auto family = textOf({0x1F468, 0x200D, 0x1F469, 0x200D, 0x1F467});

  CHECK(clustersOf(family) == std::vector<std::string>{family});
  CHECK(clustersOf(family + "x") == std::vector<std::string>{family, "x"});
}

TEST_CASE("graphemes keeps a skin tone modifier with its base")
{
  const auto thumb = textOf({0x1F44D, 0x1F3FD});

  CHECK(clustersOf(thumb) == std::vector<std::string>{thumb});
}

TEST_CASE("graphemes keeps a Devanagari conjunct with its virama (GB9c)")
{
  const auto conjunct = textOf({0x0915, 0x094D, 0x0937});

  CHECK(clustersOf(conjunct) == std::vector<std::string>{conjunct});
}

TEST_CASE("graphemes returns slices that point into the input")
{
  const auto text = std::string{"ab"};
  const auto range = nacar::graphemes(text);

  REQUIRE(range.has_value());
  const auto first = *std::ranges::begin(*range);
  CHECK(first.data() == text.data());
  CHECK(first.size() == 1);
}

TEST_CASE("graphemes slices cover the input exactly with no gaps")
{
  const auto mixed = textOf({'a', 0x0D, 0x0A, 0x1F1FA, 0x1F1F8, 'e', 0x0301,
                             0x1100, 0x1161, 0x11A8, 0x0915, 0x094D, 0x0937});

  auto joined = std::string{};
  for (const auto& cluster : clustersOf(mixed)) {
    joined += cluster;
  }

  CHECK(joined == mixed);
}

TEST_CASE("graphemes rejects each kind of invalid UTF-8")
{
  const auto text = GENERATE(from_range(INVALID_TEXTS));

  CHECK(failsWith(nacar::graphemes(text), nacar::text_errors::INVALID_UTF8));
}

TEST_CASE("every grapheme operation rejects invalid UTF-8 with the UTF-8 error")
{
  const auto text = GENERATE(from_range(INVALID_TEXTS));

  CHECK(failsWith(nacar::graphemes(text), nacar::text_errors::INVALID_UTF8));
  CHECK(failsWith(nacar::nextGraphemeBoundary(text, 0),
                  nacar::text_errors::INVALID_UTF8));
  CHECK(failsWith(nacar::previousGraphemeBoundary(text, text.size()),
                  nacar::text_errors::INVALID_UTF8));
  CHECK(
      failsWith(nacar::graphemeCount(text), nacar::text_errors::INVALID_UTF8));
}

TEST_CASE("graphemes works with std::ranges algorithms")
{
  const auto range = nacar::graphemes("abc");

  REQUIRE(range.has_value());
  CHECK(std::ranges::distance(*range) == 3);
  CHECK(std::ranges::count_if(*range, [](std::string_view cluster) {
          return cluster != "b";
        }) == 2);
}

TEST_CASE("copies of a grapheme iterator advance independently")
{
  const auto range = nacar::graphemes("ab");

  REQUIRE(range.has_value());
  auto first = std::ranges::begin(*range);
  const auto copy = first;
  ++first;

  CHECK(*copy == "a");
  CHECK(*first == "b");
}

TEST_CASE("nextGraphemeBoundary steps from one boundary to the next")
{
  CHECK(nacar::nextGraphemeBoundary("abc", 0) == 1);
  CHECK(nacar::nextGraphemeBoundary("abc", 1) == 2);
  CHECK(nacar::nextGraphemeBoundary("abc", 2) == 3);
}

TEST_CASE("nextGraphemeBoundary jumps over a whole multi-byte cluster")
{
  const auto mark = textOf({'e', 0x0301, 'x'});
  const auto flags = textOf({0x1F1FA, 0x1F1F8, 0x1F1E9, 0x1F1EA});

  CHECK(nacar::nextGraphemeBoundary(mark, 0) == 3);
  CHECK(nacar::nextGraphemeBoundary(flags, 0) == 8);
  CHECK(nacar::nextGraphemeBoundary(flags, 8) == 16);
}

TEST_CASE("nextGraphemeBoundary rejects an offset inside a cluster")
{
  const auto mark = textOf({'e', 0x0301, 'x'});
  const auto flags = textOf({0x1F1FA, 0x1F1F8, 0x1F1E9, 0x1F1EA});

  CHECK(failsWith(nacar::nextGraphemeBoundary(mark, 1),
                  nacar::text_errors::NOT_A_BOUNDARY));
  CHECK(failsWith(nacar::nextGraphemeBoundary("\r\n", 1),
                  nacar::text_errors::NOT_A_BOUNDARY));
  CHECK(failsWith(nacar::nextGraphemeBoundary(textOf({0xE9}), 1),
                  nacar::text_errors::NOT_A_BOUNDARY));
  CHECK(failsWith(nacar::nextGraphemeBoundary(flags, 4),
                  nacar::text_errors::NOT_A_BOUNDARY));
  CHECK(failsWith(nacar::nextGraphemeBoundary(flags, 12),
                  nacar::text_errors::NOT_A_BOUNDARY));
}

TEST_CASE("nextGraphemeBoundary rejects the end of the text and empty text")
{
  CHECK(failsWith(nacar::nextGraphemeBoundary("abc", 3),
                  nacar::text_errors::OFFSET_OUT_OF_RANGE));
  CHECK(failsWith(nacar::nextGraphemeBoundary(std::string_view{}, 0),
                  nacar::text_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE("nextGraphemeBoundary rejects an offset past the end")
{
  CHECK(failsWith(nacar::nextGraphemeBoundary("abc", 4),
                  nacar::text_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE("previousGraphemeBoundary steps back from the end of the text")
{
  CHECK(nacar::previousGraphemeBoundary("abc", 3) == 2);
  CHECK(nacar::previousGraphemeBoundary("abc", 2) == 1);
  CHECK(nacar::previousGraphemeBoundary("abc", 1) == 0);
}

TEST_CASE("previousGraphemeBoundary returns the start of the cluster before "
          "the offset")
{
  const auto mark = textOf({'e', 0x0301, 'x'});
  const auto flags = textOf({0x1F1FA, 0x1F1F8, 0x1F1E9, 0x1F1EA});

  CHECK(nacar::previousGraphemeBoundary(mark, 4) == 3);
  CHECK(nacar::previousGraphemeBoundary(mark, 3) == 0);
  CHECK(nacar::previousGraphemeBoundary(flags, 16) == 8);
  CHECK(nacar::previousGraphemeBoundary(flags, 8) == 0);
}

TEST_CASE("previousGraphemeBoundary rejects an offset inside a cluster")
{
  const auto mark = textOf({'e', 0x0301, 'x'});
  const auto flags = textOf({0x1F1FA, 0x1F1F8, 0x1F1E9, 0x1F1EA});

  CHECK(failsWith(nacar::previousGraphemeBoundary(mark, 1),
                  nacar::text_errors::NOT_A_BOUNDARY));
  CHECK(failsWith(nacar::previousGraphemeBoundary(mark, 2),
                  nacar::text_errors::NOT_A_BOUNDARY));
  CHECK(failsWith(nacar::previousGraphemeBoundary("\r\na", 1),
                  nacar::text_errors::NOT_A_BOUNDARY));
  CHECK(failsWith(nacar::previousGraphemeBoundary(flags, 4),
                  nacar::text_errors::NOT_A_BOUNDARY));
  CHECK(failsWith(nacar::previousGraphemeBoundary(flags, 12),
                  nacar::text_errors::NOT_A_BOUNDARY));
}

TEST_CASE("previousGraphemeBoundary rejects an offset inside a code point")
{
  CHECK(failsWith(nacar::previousGraphemeBoundary(textOf({0xE9}), 1),
                  nacar::text_errors::NOT_A_BOUNDARY));
}

TEST_CASE("previousGraphemeBoundary rejects offset zero and empty text")
{
  CHECK(failsWith(nacar::previousGraphemeBoundary("abc", 0),
                  nacar::text_errors::OFFSET_OUT_OF_RANGE));
  CHECK(failsWith(nacar::previousGraphemeBoundary(std::string_view{}, 0),
                  nacar::text_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE("previousGraphemeBoundary rejects an offset past the end")
{
  CHECK(failsWith(nacar::previousGraphemeBoundary("abc", 4),
                  nacar::text_errors::OFFSET_OUT_OF_RANGE));
}

TEST_CASE("graphemeCount counts the clusters of mixed text")
{
  const auto mixed =
      textOf({'a',     0x0D,   0x0A,    0x1F1FA, 0x1F1F8, 0x1F1E9, 0x1F1EA,
              'e',     0x0301, 0x1100,  0x1161,  0x11A8,  0x1F468, 0x200D,
              0x1F469, 0x200D, 0x1F467, 0x0915,  0x094D,  0x0937});

  CHECK(nacar::graphemeCount(mixed) == 8);
}

TEST_CASE("graphemeCount counts an odd regional indicator run as a pair and "
          "a single")
{
  CHECK(nacar::graphemeCount(textOf({0x1F1FA, 0x1F1F8, 0x1F1E9})) == 2);
}

TEST_CASE("nextGraphemeBoundary and previousGraphemeBoundary agree with the "
          "clusters of mixed text")
{
  const auto expected = std::vector<std::string>{
      "a",
      "\r\n",
      textOf({0x1F1FA, 0x1F1F8}),
      textOf({0x1F1E9, 0x1F1EA}),
      textOf({'e', 0x0301}),
      textOf({0x1100, 0x1161, 0x11A8}),
      textOf({0x1F468, 0x200D, 0x1F469, 0x200D, 0x1F467}),
      textOf({0x0915, 0x094D, 0x0937}),
  };
  auto mixed = std::string{};
  for (const auto& cluster : expected) {
    mixed += cluster;
  }
  const auto offsets = offsetsOf(expected);

  CHECK(clustersOf(mixed) == expected);

  auto forward = std::vector<std::size_t>{0};
  for (auto offset = std::size_t{0}; offset < mixed.size();) {
    const auto next = nacar::nextGraphemeBoundary(mixed, offset);
    REQUIRE(next.has_value());
    forward.push_back(*next);
    offset = *next;
  }
  CHECK(forward == offsets);

  auto backward = std::vector<std::size_t>{mixed.size()};
  for (auto offset = mixed.size(); offset > 0;) {
    const auto previous = nacar::previousGraphemeBoundary(mixed, offset);
    REQUIRE(previous.has_value());
    backward.push_back(*previous);
    offset = *previous;
  }
  std::ranges::reverse(backward);
  CHECK(backward == offsets);
}

TEST_CASE("the text error catalog pins the grapheme codes")
{
  CHECK(nacar::text_errors::NOT_A_BOUNDARY.code == "text.not-a-boundary");
  CHECK(nacar::text_errors::OFFSET_OUT_OF_RANGE.code ==
        "text.offset-out-of-range");
}

TEST_CASE(
    "grapheme iterator postfix increment returns the cluster before advancing")
{
  const auto range = nacar::graphemes("ab");
  REQUIRE(range.has_value());
  auto iterator = range->begin();
  const auto previous = iterator++;

  CHECK(*previous == "a");
  CHECK(*iterator == "b");
}
