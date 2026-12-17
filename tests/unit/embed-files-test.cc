#include "embedFixtureFiles.hxx"
#include "embedNamespacedFiles.hxx"

#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>

TEST_CASE("embedded files keep the order they were given in")
{
  const auto files = nacar::test::embedFixtureFiles();
  REQUIRE(files.size() == 2);
  CHECK(files[0].name == "zero-byte.bin");
  CHECK(files[1].name == "nul-byte.bin");
}

TEST_CASE("an embedded empty file has no bytes")
{
  const auto files = nacar::test::embedFixtureFiles();
  REQUIRE(files.size() == 2);
  CHECK(files[0].bytes.empty());
}

TEST_CASE("an embedded file keeps a NUL byte and bytes above 127")
{
  const auto files = nacar::test::embedFixtureFiles();
  REQUIRE(files.size() == 2);
  const auto expected = std::array<std::uint8_t, 4>{'a', 0x00, 0xff, 'b'};
  CHECK(files[1].bytes.size() == expected.size());
  CHECK(std::ranges::equal(files[1].bytes, expected));
}

TEST_CASE("a NAMESPACE argument places the table in that namespace")
{
  const auto files = nacar::embedtest::embedNamespacedFiles();
  REQUIRE(files.size() == 1);
  CHECK(files[0].name == "nul-byte.bin");
  CHECK(files[0].bytes.size() == 4);
}
