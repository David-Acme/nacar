#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/base/validate/rules.hxx>
#include <nacar/base/validate/validate-errors.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace
{
namespace errors = nacar::validate_errors;

template <typename T>
concept Rangeable = requires(T low, T high) { nacar::range(low, high); };

std::string sixtyFour(char value)
{
  std::string text(64, value);
  return text;
}

std::string label(char value, std::size_t length)
{
  std::string text(length, value);
  return text;
}
}

TEST_CASE("notEmpty rejects only the empty string")
{
  const auto rule = nacar::notEmpty();

  CHECK(rule.check(std::string_view{}) == &errors::EMPTY);
  CHECK(rule.check(std::string{}) == &errors::EMPTY);
  CHECK(rule.check(std::string_view{" "}) == nullptr);
  CHECK(rule.check(std::string{"\0", 1}) == nullptr);
}

TEST_CASE("notBlank rejects the empty string")
{
  CHECK(nacar::notBlank().check(std::string_view{}) == &errors::BLANK);
}

TEST_CASE("notBlank rejects each Unicode White_Space code point on its own")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "\x09", "\x0A", "\x0B", "\x0C", "\x0D",
               " ", "\xC2\x85", "\xC2\xA0", "\xE1\x9A\x80", "\xE2\x80\x80",
               "\xE2\x80\x81", "\xE2\x80\x82", "\xE2\x80\x83", "\xE2\x80\x84",
               "\xE2\x80\x85", "\xE2\x80\x86", "\xE2\x80\x87", "\xE2\x80\x88",
               "\xE2\x80\x89", "\xE2\x80\x8A", "\xE2\x80\xA8", "\xE2\x80\xA9",
               "\xE2\x80\xAF", "\xE2\x81\x9F", "\xE3\x80\x80");

  CHECK(nacar::notBlank().check(text) == &errors::BLANK);
}

TEST_CASE("notBlank rejects strings made only of White_Space code points")
{
  CHECK(nacar::notBlank().check(std::string_view{" \t\n\r\v\f"}) ==
        &errors::BLANK);
  CHECK(nacar::notBlank().check(std::string_view{"\xE2\x80\x83\xE3\x80\x80"
                                                 "\xC2\xA0"}) ==
        &errors::BLANK);
  CHECK(nacar::notBlank().check(std::string_view{"\xC2\x85\xE2\x80\xA8"
                                                 "\xE2\x80\xA9"}) ==
        &errors::BLANK);
}

TEST_CASE("notBlank accepts code points that are not White_Space")
{
  const auto text =
      GENERATE(as<std::string_view>{}, "\x1C", "\x1F", "\x7F", "\xC2\x84",
               "\xC2\x9F", "\xC2\xA1", "\xE1\xA0\x8E", "\xE1\xBF\xBF",
               "\xE2\x80\x8B", "\xE2\x80\x8C", "\xE2\x80\x90", "\xE2\x80\x91",
               "\xE2\x81\xA0", "\xE3\x80\x81", "\xEF\xBB\xBF");

  CHECK(nacar::notBlank().check(text) == nullptr);
}

TEST_CASE("notBlank accepts a string with a NUL byte and no other text")
{
  CHECK(nacar::notBlank().check(std::string{"\0", 1}) == nullptr);
}

TEST_CASE("notBlank accepts text that has White_Space around it")
{
  CHECK(nacar::notBlank().check(std::string_view{" \t a \n"}) == nullptr);
  CHECK(nacar::notBlank().check(std::string_view{"\xC2\xA0x\xE3\x80\x80"}) ==
        nullptr);
  CHECK(nacar::notBlank().check(
            std::string_view{"\xE2\x80\x8B \xE2\x80\x8B"}) == nullptr);
}

TEST_CASE(
    "every ill-formed UTF-8 byte class is INVALID_TEXT for each text rule")
{
  const auto [name, text] = GENERATE(table<std::string_view, std::string_view>({
      {"truncated lead byte at the end", "\xC3"},
      {"truncated three-byte sequence", "\xE2\x82"},
      {"truncated four-byte sequence", "\xF0\x9F\x98"},
      {"truncated sequence then ASCII", "\xE2\x82\x41"},
      {"overlong two-byte NUL", "\xC0\x80"},
      {"overlong two-byte U+007F", "\xC1\xBF"},
      {"overlong three-byte NUL", "\xE0\x80\x80"},
      {"overlong three-byte U+007F", "\xE0\x81\xBF"},
      {"overlong four-byte NUL", "\xF0\x80\x80\x80"},
      {"surrogate U+D800", "\xED\xA0\x80"},
      {"surrogate U+DFFF", "\xED\xBF\xBF"},
      {"above U+10FFFF with lead F4 90", "\xF4\x90\x80\x80"},
      {"above U+10FFFF with lead F4 BF", "\xF4\xBF\xBF\xBF"},
      {"lone continuation byte", "\x80"},
      {"lone continuation byte after ASCII", "a\xBF"},
      {"lead byte F5", "\xF5\x80\x80\x80"},
      {"lead byte F8", "\xF8\x88\x80\x80\x80"},
      {"byte FE", "\xFE"},
      {"byte FF", "\xFF"},
      {"continuation above BF after a two-byte lead", "\xC2\xC0"},
      {"continuation above BF after a three-byte lead", "\xE2\x82\xC0"},
      {"valid code point then ill-formed byte", "\xE2\x82\xAC\xFF"},
      {"White_Space then ill-formed byte", " \xFF"},
  }));

  CAPTURE(name);
  CHECK(nacar::notBlank().check(text) == &errors::INVALID_TEXT);
  CHECK(nacar::minLength(0).check(text) == &errors::INVALID_TEXT);
  CHECK(nacar::maxLength(1000).check(text) == &errors::INVALID_TEXT);
  CHECK(nacar::length(1).check(text) == &errors::INVALID_TEXT);
  CHECK(nacar::notEmpty().check(text) == nullptr);
  CHECK(nacar::email().check(text) == &errors::INVALID_EMAIL);
}

TEST_CASE("minLength accepts exactly the minimum number of code points")
{
  const auto rule = nacar::minLength(3);

  CHECK(rule.check(std::string_view{"a\xC3\xB1\xE2\x82\xAC"}) == nullptr);
  CHECK(rule.check(std::string_view{"abc"}) == nullptr);
  CHECK(rule.check(std::string_view{"abcd"}) == nullptr);
  CHECK(rule.check(std::string_view{"ab"}) == &errors::TOO_SHORT);
  CHECK(rule.check(std::string_view{""}) == &errors::TOO_SHORT);
}

TEST_CASE("minLength of zero accepts the empty string")
{
  CHECK(nacar::minLength(0).check(std::string_view{}) == nullptr);
}

TEST_CASE("maxLength counts code points, not bytes")
{
  const auto rule = nacar::maxLength(3);

  CHECK(rule.check(std::string_view{"a\xC3\xB1\xE2\x82\xAC"}) == nullptr);
  CHECK(rule.check(std::string_view{"abcd"}) == &errors::TOO_LONG);
  CHECK(rule.check(std::string_view{"\xF0\x9F\x98\x80\xF0\x9F\x98\x80"
                                    "\xF0\x9F\x98\x80"}) == nullptr);
  CHECK(rule.check(std::string_view{"\xF0\x9F\x98\x80\xF0\x9F\x98\x80"
                                    "\xF0\x9F\x98\x80\xF0\x9F\x98\x80"}) ==
        &errors::TOO_LONG);
}

TEST_CASE("maxLength of zero accepts only the empty string")
{
  CHECK(nacar::maxLength(0).check(std::string_view{}) == nullptr);
  CHECK(nacar::maxLength(0).check(std::string_view{"a"}) == &errors::TOO_LONG);
}

TEST_CASE("length requires exactly the number of code points")
{
  const auto rule = nacar::length(3);

  CHECK(rule.check(std::string_view{"a\xC3\xB1\xE2\x82\xAC"}) == nullptr);
  CHECK(rule.check(std::string_view{"ab"}) == &errors::WRONG_LENGTH);
  CHECK(rule.check(std::string_view{"abcd"}) == &errors::WRONG_LENGTH);
  CHECK(rule.check(std::string_view{}) == &errors::WRONG_LENGTH);
}

TEST_CASE("length of zero accepts only the empty string")
{
  CHECK(nacar::length(0).check(std::string_view{}) == nullptr);
  CHECK(nacar::length(0).check(std::string_view{"a"}) == &errors::WRONG_LENGTH);
}

TEST_CASE("length counts a NUL byte as one code point")
{
  CHECK(nacar::length(1).check(std::string{"\0", 1}) == nullptr);
  CHECK(nacar::length(2).check(std::string{"a\0", 2}) == nullptr);
}

TEST_CASE("length counts valid code points of every UTF-8 width as one")
{
  const auto [text, count] = GENERATE(table<std::string_view, std::size_t>({
      {"a", 1},
      {"\xC2\x80", 1},
      {"\xDF\xBF", 1},
      {"\xE0\xA0\x80", 1},
      {"\xED\x9F\xBF", 1},
      {"\xEE\x80\x80", 1},
      {"\xEF\xBF\xBF", 1},
      {"\xEF\xBB\xBF", 1},
      {"\xF0\x90\x80\x80", 1},
      {"\xF1\x80\x80\x80", 1},
      {"\xF3\xBF\xBF\xBF", 1},
      {"\xF4\x8F\xBF\xBF", 1},
      {"\xF0\x9F\x98\x80", 1},
      {"a\xC3\xB1\xE2\x82\xAC\xF0\x9F\x98\x80", 4},
  }));

  CHECK(nacar::length(count).check(text) == nullptr);
  CHECK(nacar::length(count + 1).check(text) == &errors::WRONG_LENGTH);
}

TEST_CASE("email accepts addresses that the WHATWG definition accepts")
{
  const auto address =
      GENERATE(as<std::string>{}, "a@b.co", "first.last+tag@sub.example.org",
               "USER@EXAMPLE.COM", "x@a-b.c", "user@xn--ab.co",
               "!#$%&'*+/=?^_`{|}~-@x.yz", "a.b.c@d.e.f", "1@2.3", "a@0-9.co");

  CHECK(nacar::email().check(address) == nullptr);
}

TEST_CASE("email rejects a local part that starts, ends or repeats a dot")
{
  const auto address =
      GENERATE(as<std::string>{}, ".a@b.co", "a.@b.co", "a..b@c.co", "..@b.co",
               ".@b.co", "a.b..c@d.co");

  CHECK(nacar::email().check(address) == &errors::INVALID_EMAIL);
}

TEST_CASE("email accepts the longest local part")
{
  CHECK(nacar::email().check(sixtyFour('a') + "@b.co") == nullptr);
}

TEST_CASE("email accepts a label of exactly 63 octets")
{
  CHECK(nacar::email().check("a@" + label('x', 63) + ".co") == nullptr);
}

TEST_CASE("email accepts an address of exactly 254 octets")
{
  const auto domain =
      label('x', 63) + "." + label('y', 63) + "." + label('z', 61);
  const auto address = sixtyFour('a') + "@" + domain;

  REQUIRE(address.size() == 254);
  CHECK(nacar::email().check(address) == nullptr);
}

TEST_CASE("email rejects malformed addresses")
{
  const auto address =
      GENERATE(as<std::string>{}, "", "a", "a@", "@b.co", "a@@b.co", "a@b@c.co",
               "a b@c.co", " a@b.co", "a@b.co ", "a\tb@c.co", "a@b.co\n", "a@b",
               "a@localhost", "a@.co", "a@b.", "a@b..co", "a@b.co.", "a@-b.co",
               "a@b-.co", "a@b.co-", "a@-.co", "a@b.c.-d", "a@b_c.co",
               "a\"b@c.co", "a(b@c.co", "a)b@c.co", "a,b@c.co", "a;b@c.co",
               "a:b@c.co", "a<b@c.co", "a>b@c.co", "a[b@c.co", "a]b@c.co",
               "a\\b@c.co", "\xC3\xB1@b.co", "a@\xC3\xB1.co", "a@b.c\xC3\xB1");

  CHECK(nacar::email().check(address) == &errors::INVALID_EMAIL);
}

TEST_CASE("email rejects a NUL byte inside the address")
{
  CHECK(nacar::email().check(std::string{"a@b.co\0", 7}) ==
        &errors::INVALID_EMAIL);
  CHECK(nacar::email().check(std::string{"a\0b@c.co", 8}) ==
        &errors::INVALID_EMAIL);
}

TEST_CASE("email rejects a local part of 65 octets")
{
  CHECK(nacar::email().check(std::string(65, 'a') + "@b.co") ==
        &errors::INVALID_EMAIL);
}

TEST_CASE("email rejects a label of 64 octets")
{
  CHECK(nacar::email().check("a@" + label('x', 64) + ".co") ==
        &errors::INVALID_EMAIL);
}

TEST_CASE("email rejects an address of 255 octets")
{
  const auto domain =
      label('x', 63) + "." + label('y', 63) + "." + label('z', 62);
  const auto address = sixtyFour('a') + "@" + domain;

  REQUIRE(address.size() == 255);
  CHECK(nacar::email().check(address) == &errors::INVALID_EMAIL);
}

TEST_CASE("range accepts both bounds and rejects values just outside them")
{
  const auto rule = nacar::range(1, 10);

  CHECK(rule.check(0) == &errors::OUT_OF_RANGE);
  CHECK(rule.check(1) == nullptr);
  CHECK(rule.check(5) == nullptr);
  CHECK(rule.check(10) == nullptr);
  CHECK(rule.check(11) == &errors::OUT_OF_RANGE);
}

TEST_CASE("range accepts the limits of 64-bit integers")
{
  const auto rule = nacar::range(std::numeric_limits<std::int64_t>::min(),
                                 std::numeric_limits<std::int64_t>::max());

  CHECK(rule.check(std::numeric_limits<std::int64_t>::min()) == nullptr);
  CHECK(rule.check(std::numeric_limits<std::int64_t>::max()) == nullptr);
  CHECK(rule.check(std::int64_t{0}) == nullptr);
}

TEST_CASE("range compares unsigned values against unsigned bounds")
{
  const auto rule = nacar::range(0U, 5U);

  CHECK(rule.check(0U) == nullptr);
  CHECK(rule.check(5U) == nullptr);
  CHECK(rule.check(6U) == &errors::OUT_OF_RANGE);
  CHECK(rule.check(std::numeric_limits<unsigned>::max()) ==
        &errors::OUT_OF_RANGE);
}

TEST_CASE("range on floating point accepts inclusive bounds and signed zero")
{
  const auto rule = nacar::range(0.0, 1.0);

  CHECK(rule.check(0.0) == nullptr);
  CHECK(rule.check(-0.0) == nullptr);
  CHECK(rule.check(0.5) == nullptr);
  CHECK(rule.check(1.0) == nullptr);
  CHECK(rule.check(1.0000000000000002) == &errors::OUT_OF_RANGE);
  CHECK(rule.check(-0.0000001) == &errors::OUT_OF_RANGE);
}

TEST_CASE("range on floating point rejects NaN and infinities")
{
  const auto rule = nacar::range(0.0, 1.0);

  CHECK(rule.check(std::numeric_limits<double>::quiet_NaN()) ==
        &errors::OUT_OF_RANGE);
  CHECK(rule.check(std::numeric_limits<double>::infinity()) ==
        &errors::OUT_OF_RANGE);
  CHECK(rule.check(-std::numeric_limits<double>::infinity()) ==
        &errors::OUT_OF_RANGE);
}

TEST_CASE("range with equal bounds accepts only that value")
{
  const auto rule = nacar::range(5, 5);

  CHECK(rule.check(4) == &errors::OUT_OF_RANGE);
  CHECK(rule.check(5) == nullptr);
  CHECK(rule.check(6) == &errors::OUT_OF_RANGE);
}

TEST_CASE("range with a minimum above the maximum rejects every value")
{
  const auto rule = nacar::range(10, 1);

  CHECK(rule.check(1) == &errors::OUT_OF_RANGE);
  CHECK(rule.check(5) == &errors::OUT_OF_RANGE);
  CHECK(rule.check(10) == &errors::OUT_OF_RANGE);
}

TEST_CASE("range with a NaN bound rejects every value")
{
  const auto nan = std::numeric_limits<double>::quiet_NaN();

  CHECK(nacar::range(nan, 1.0).check(0.0) == &errors::OUT_OF_RANGE);
  CHECK(nacar::range(0.0, nan).check(0.0) == &errors::OUT_OF_RANGE);
}

TEST_CASE("range applies only to integers and floating point, not bool")
{
  STATIC_REQUIRE(Rangeable<int>);
  STATIC_REQUIRE(Rangeable<std::uint8_t>);
  STATIC_REQUIRE(Rangeable<double>);
  STATIC_REQUIRE(!Rangeable<bool>);
  STATIC_REQUIRE(!Rangeable<std::string>);
  STATIC_REQUIRE(!Rangeable<const char*>);
}

TEST_CASE("range accepts only a value of the exact type of its bounds")
{
  using IntRange = decltype(nacar::range(1, 10));

  STATIC_REQUIRE(nacar::RuleFor<IntRange, int>);
  STATIC_REQUIRE(!nacar::RuleFor<IntRange, long>);
  STATIC_REQUIRE(!nacar::RuleFor<IntRange, double>);
}

TEST_CASE("string rules apply to std::string and std::string_view only")
{
  using NotEmpty = decltype(nacar::notEmpty());
  using MaxLength = decltype(nacar::maxLength(3));
  using Email = decltype(nacar::email());

  STATIC_REQUIRE(nacar::RuleFor<NotEmpty, std::string>);
  STATIC_REQUIRE(nacar::RuleFor<NotEmpty, std::string_view>);
  STATIC_REQUIRE(!nacar::RuleFor<NotEmpty, int>);
  STATIC_REQUIRE(!nacar::RuleFor<NotEmpty, const char*>);
  STATIC_REQUIRE(!nacar::RuleFor<NotEmpty, bool>);
  STATIC_REQUIRE(!nacar::RuleFor<MaxLength, double>);
  STATIC_REQUIRE(!nacar::RuleFor<Email, int>);
  STATIC_REQUIRE(nacar::RuleFor<Email, std::string>);
}

TEST_CASE(
    "validatable members are strings, arithmetic values and optionals of them")
{
  STATIC_REQUIRE(nacar::ValidatableMember<std::string>);
  STATIC_REQUIRE(nacar::ValidatableMember<std::string_view>);
  STATIC_REQUIRE(nacar::ValidatableMember<int>);
  STATIC_REQUIRE(nacar::ValidatableMember<double>);
  STATIC_REQUIRE(nacar::ValidatableMember<std::optional<std::string>>);
  STATIC_REQUIRE(!nacar::ValidatableMember<const char*>);
  STATIC_REQUIRE(!nacar::ValidatableMember<std::optional<std::optional<int>>>);
  STATIC_REQUIRE(!nacar::ValidatableMember<std::vector<int>>);
}
