#include "nacFixture.hxx"
#include "nacReference.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/verifier.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <span>
#include <string_view>

namespace
{
using nacar::test::nac::nacFixture;
using nacar::test::nac::nacReference;
using nacar::vm::decodeBlob;
using nacar::vm::verifyProgram;

constexpr std::string_view BLOB_NAME = "card.nacb";
}

TEST_CASE("the embedded blob is byte-identical to nacar compile output",
          "[nac-build]")
{
  const auto embedded = nacFixture();
  const auto reference = nacReference();
  REQUIRE(embedded.size() == 1);
  REQUIRE(reference.size() == 1);
  REQUIRE(embedded[0].name == BLOB_NAME);
  REQUIRE(reference[0].name == BLOB_NAME);
  REQUIRE(!embedded[0].bytes.empty());
  REQUIRE(std::ranges::equal(embedded[0].bytes, reference[0].bytes));
}

TEST_CASE("the embedded blob decodes and verifies", "[nac-build]")
{
  const auto decoded = decodeBlob(nacFixture()[0].bytes);
  REQUIRE(decoded.has_value());
  REQUIRE(verifyProgram(*decoded).has_value());
}
