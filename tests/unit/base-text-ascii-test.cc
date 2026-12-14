#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <nacar/base/text/ascii.hxx>
#include <string>
#include <string_view>

TEST_CASE("trimAscii returns the empty text for the empty text")
{
  CHECK(nacar::trimAscii(std::string_view{}).empty());
}

TEST_CASE(
    "trimAscii returns the empty text for text made only of ASCII whitespace")
{
  const auto text = GENERATE(std::string_view{" "}, std::string_view{"\t"},
                             std::string_view{"\n"}, std::string_view{"\r"},
                             std::string_view{"\v"}, std::string_view{"\f"},
                             std::string_view{" \t\r\n\v\f "});

  CHECK(nacar::trimAscii(text).empty());
}

TEST_CASE("trimAscii removes leading and trailing ASCII whitespace")
{
  CHECK(nacar::trimAscii("  a b \t") == "a b");
}

TEST_CASE("trimAscii keeps interior whitespace")
{
  CHECK(nacar::trimAscii("a \t b") == "a \t b");
}

TEST_CASE("trimAscii keeps text without surrounding whitespace")
{
  CHECK(nacar::trimAscii("abc") == "abc");
}

TEST_CASE("trimAscii does not trim non-ASCII spaces")
{
  CHECK(nacar::trimAscii("\xC2\xA0x\xC2\xA0") == "\xC2\xA0x\xC2\xA0");
  CHECK(nacar::trimAscii("\xE3\x80\x80x") == "\xE3\x80\x80x");
}

TEST_CASE("trimAscii keeps NUL bytes, which are not whitespace")
{
  const auto text = std::string_view{"\0a", 2};

  CHECK(nacar::trimAscii(text) == text);
}

TEST_CASE("trimAscii returns a view into the original text")
{
  const auto text = std::string_view{"  xy  "};

  const auto trimmed = nacar::trimAscii(text);

  CHECK(trimmed.data() == text.data() + 2);
  CHECK(trimmed.size() == 2);
}

TEST_CASE("equalsIgnoreAsciiCase treats two empty texts as equal")
{
  CHECK(nacar::equalsIgnoreAsciiCase(std::string_view{}, std::string_view{}));
}

TEST_CASE("equalsIgnoreAsciiCase ignores the case of ASCII letters")
{
  CHECK(nacar::equalsIgnoreAsciiCase("Hello", "hELLO"));
  CHECK(nacar::equalsIgnoreAsciiCase("Z", "z"));
}

TEST_CASE("equalsIgnoreAsciiCase rejects texts of different length")
{
  CHECK_FALSE(nacar::equalsIgnoreAsciiCase("a", "ab"));
  CHECK_FALSE(nacar::equalsIgnoreAsciiCase("", "a"));
}

TEST_CASE("equalsIgnoreAsciiCase does not fold ASCII that is not a letter")
{
  CHECK_FALSE(nacar::equalsIgnoreAsciiCase("[", "{"));
  CHECK_FALSE(nacar::equalsIgnoreAsciiCase("@", "`"));
  CHECK_FALSE(nacar::equalsIgnoreAsciiCase("`", "@"));
}

TEST_CASE("equalsIgnoreAsciiCase does not fold non-ASCII letters")
{
  CHECK_FALSE(nacar::equalsIgnoreAsciiCase("\xC3\xA9", "\xC3\x89"));
}

TEST_CASE("equalsIgnoreAsciiCase compares every byte of a long text")
{
  CHECK(nacar::equalsIgnoreAsciiCase("abcdefghijklmnopqrstuvwxyz0123",
                                     "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123"));
  CHECK_FALSE(nacar::equalsIgnoreAsciiCase("abcdefghijklmnopqrstuvwxyz0123",
                                           "ABCDEFGHIJKLMNOPQRSTUVWXYZ0124"));
}

TEST_CASE("equalsIgnoreAsciiCase treats NUL as an ordinary byte")
{
  CHECK_FALSE(nacar::equalsIgnoreAsciiCase(std::string_view{"a\0", 2}, "a"));
  CHECK(nacar::equalsIgnoreAsciiCase(std::string_view{"a\0", 2},
                                     std::string_view{"A\0", 2}));
}

TEST_CASE("toLowerAscii lowers ASCII letters and keeps other ASCII")
{
  CHECK(nacar::toLowerAscii("ABC xyz 123") == "abc xyz 123");
  CHECK(nacar::toLowerAscii("[@`{^~") == "[@`{^~");
}

TEST_CASE("toLowerAscii returns the empty text for the empty text")
{
  CHECK(nacar::toLowerAscii(std::string_view{}).empty());
}

TEST_CASE("toLowerAscii leaves non-ASCII bytes unchanged")
{
  CHECK(nacar::toLowerAscii("\xC3\x89T") == "\xC3\x89t");
}

TEST_CASE("toLowerAscii keeps embedded NUL bytes")
{
  CHECK(nacar::toLowerAscii(std::string_view{"A\0B", 3}) ==
        std::string_view{"a\0b", 3});
}

TEST_CASE("toLowerAscii returns a text of the same length")
{
  const auto text = std::string_view{"MiXeD"};

  CHECK(nacar::toLowerAscii(text).size() == text.size());
}
