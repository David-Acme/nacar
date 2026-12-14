#include "base/id/secure-random.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

TEST_CASE("fillSecureRandom accepts an empty span")
{
  const auto empty = std::span<std::uint8_t>{};

  nacar::id_detail::fillSecureRandom(empty);

  CHECK(empty.empty());
}

TEST_CASE("fillSecureRandom overwrites every requested byte")
{
  constexpr auto SENTINEL = std::uint8_t{0xAA};
  auto buffer = std::vector<std::uint8_t>(4096, SENTINEL);

  nacar::id_detail::fillSecureRandom(buffer);

  CHECK(std::ranges::count(buffer, SENTINEL) < 256);
}

TEST_CASE("fillSecureRandom writes only inside the span it is given")
{
  constexpr auto SENTINEL = std::uint8_t{0xAA};
  auto buffer = std::vector<std::uint8_t>(64, SENTINEL);

  nacar::id_detail::fillSecureRandom(std::span{buffer}.subspan(16, 32));

  for (auto index = std::size_t{0}; index < 16; ++index) {
    CHECK(buffer[index] == SENTINEL);
  }
  for (auto index = std::size_t{48}; index < 64; ++index) {
    CHECK(buffer[index] == SENTINEL);
  }
  CHECK(std::ranges::count(std::span{buffer}.subspan(16, 32), SENTINEL) < 32);
}

TEST_CASE("fillSecureRandom produces different bytes on each call")
{
  auto first = std::vector<std::uint8_t>(32, 0);
  auto second = std::vector<std::uint8_t>(32, 0);

  nacar::id_detail::fillSecureRandom(first);
  nacar::id_detail::fillSecureRandom(second);

  CHECK(first != second);
}

TEST_CASE("fillSecureRandom fills a buffer of one mebibyte")
{
  auto buffer = std::vector<std::uint8_t>(1U << 20U, 0);

  nacar::id_detail::fillSecureRandom(buffer);

  CHECK(std::ranges::count(buffer, std::uint8_t{0}) < (1U << 20U) / 2);
}
