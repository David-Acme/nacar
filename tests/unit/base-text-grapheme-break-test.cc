#include "graphemeBreakTestFiles.hxx"

#include <algorithm>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <nacar/base/text/grapheme.hxx>
#include <nacar/base/text/utf8.hxx>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utf8proc.h>
#include <vector>

namespace
{
constexpr std::size_t GRAPHEME_BREAK_LINE_COUNT = 853;
constexpr std::string_view UNICODE_VERSION = "18.0.0";
constexpr std::string_view BREAK_SYMBOL = "\xC3\xB7";
constexpr std::string_view NO_BREAK_SYMBOL = "\xC3\x97";
constexpr std::string_view BLANKS = " \t";

struct Sample
{
  std::string text;
  std::vector<std::size_t> boundaries;
};

bool isDataLine(std::string_view line)
{
  const auto first = line.find_first_not_of(BLANKS);
  if (first == std::string_view::npos) {
    return false;
  }
  const auto symbol = line.substr(first);
  return symbol.starts_with(BREAK_SYMBOL) ||
         symbol.starts_with(NO_BREAK_SYMBOL);
}

std::vector<std::string_view> tokensOf(std::string_view data)
{
  auto tokens = std::vector<std::string_view>{};
  while (true) {
    const auto first = data.find_first_not_of(BLANKS);
    if (first == std::string_view::npos) {
      return tokens;
    }
    data.remove_prefix(first);
    const auto last = data.find_first_of(BLANKS);
    tokens.push_back(data.substr(0, last));
    if (last == std::string_view::npos) {
      return tokens;
    }
    data.remove_prefix(last);
  }
}

Sample parseSample(std::string_view line)
{
  auto sample = Sample{};
  for (const auto token : tokensOf(line.substr(0, line.find('#')))) {
    if (token == BREAK_SYMBOL) {
      sample.boundaries.push_back(sample.text.size());
      continue;
    }
    if (token == NO_BREAK_SYMBOL) {
      continue;
    }
    auto codePoint = std::uint32_t{0};
    const auto parsed =
        std::from_chars(token.data(), token.data() + token.size(), codePoint,
                        16);
    REQUIRE(parsed.ec == std::errc{});
    REQUIRE(parsed.ptr == token.data() + token.size());
    REQUIRE(nacar::appendUtf8(sample.text, static_cast<char32_t>(codePoint))
                .has_value());
  }
  return sample;
}

std::size_t offsetOf(std::string_view text, std::string_view cluster)
{
  return static_cast<std::size_t>(cluster.data() - text.data());
}

void checkSample(const Sample& sample)
{
  const auto& text = sample.text;
  const auto clusters = nacar::graphemes(text);
  REQUIRE(clusters.has_value());

  auto joined = std::string{};
  auto fromRange = std::vector<std::size_t>{0};
  for (const auto cluster : *clusters) {
    joined.append(cluster);
    fromRange.push_back(offsetOf(text, cluster) + cluster.size());
  }
  CHECK(joined == text);
  CHECK(fromRange == sample.boundaries);

  auto forward = std::vector<std::size_t>{0};
  for (auto offset = std::size_t{0}; offset < text.size();) {
    const auto next = nacar::nextGraphemeBoundary(text, offset);
    REQUIRE(next.has_value());
    forward.push_back(*next);
    offset = *next;
  }
  CHECK(forward == sample.boundaries);

  auto backward = std::vector<std::size_t>{text.size()};
  for (auto offset = text.size(); offset > 0;) {
    const auto previous = nacar::previousGraphemeBoundary(text, offset);
    REQUIRE(previous.has_value());
    backward.push_back(*previous);
    offset = *previous;
  }
  std::ranges::reverse(backward);
  CHECK(backward == sample.boundaries);

  const auto count = nacar::graphemeCount(text);
  REQUIRE(count.has_value());
  CHECK(*count == sample.boundaries.size() - 1);
}
}

TEST_CASE("utf8proc implements the Unicode version of the committed "
          "GraphemeBreakTest file")
{
  CHECK(std::string_view{utf8proc_unicode_version()} == UNICODE_VERSION);
}

TEST_CASE("graphemes matches every line of GraphemeBreakTest 18.0.0")
{
  const auto files = nacar::test::graphemeBreakTestFiles();
  REQUIRE(files.size() == 1);
  CHECK(files[0].name == "GraphemeBreakTest-18.0.0.txt");
  auto file = std::istringstream{
      std::string{files[0].bytes.begin(), files[0].bytes.end()}};

  auto checked = std::size_t{0};
  auto line = std::string{};
  while (std::getline(file, line)) {
    if (!isDataLine(line)) {
      continue;
    }
    INFO("GraphemeBreakTest line: " << line);
    checkSample(parseSample(line));
    ++checked;
  }

  CHECK(checked == GRAPHEME_BREAK_LINE_COUNT);
}
