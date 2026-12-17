#include "base/id/secure-random.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cerrno>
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

TEST_CASE("fillRandom retries after EINTR until the span is full")
{
  auto calls = std::size_t{0};
  auto buffer = std::vector<std::uint8_t>(10, 0);

  nacar::id_detail::fillRandom(buffer, [&calls](std::span<std::uint8_t> bytes) {
    ++calls;
    if (calls <= 3) {
      return nacar::id_detail::RandomRead{.count = -1, .error = EINTR};
    }
    std::ranges::fill(bytes, std::uint8_t{0x5A});
    return nacar::id_detail::RandomRead{.count = static_cast<std::ptrdiff_t>(
                                            bytes.size()),
                                        .error = 0};
  });

  CHECK(calls == 4);
  CHECK(std::ranges::count(buffer, std::uint8_t{0x5A}) == 10);
}

TEST_CASE("fillRandom continues from the unfilled tail after a short read")
{
  auto requests = std::vector<std::size_t>{};
  auto buffer = std::vector<std::uint8_t>(10, 0);

  nacar::id_detail::fillRandom(buffer, [&requests](
                                           std::span<std::uint8_t> bytes) {
    requests.push_back(bytes.size());
    const auto count = std::min<std::size_t>(bytes.size(), 4);
    std::ranges::fill(bytes.first(count), std::uint8_t{0x5A});
    return nacar::id_detail::RandomRead{.count =
                                            static_cast<std::ptrdiff_t>(count),
                                        .error = 0};
  });

  CHECK(requests == std::vector<std::size_t>{10, 6, 2});
  CHECK(std::ranges::count(buffer, std::uint8_t{0x5A}) == 10);
}

TEST_CASE("fillRandom fills the last byte after a read that leaves one byte")
{
  auto requests = std::vector<std::size_t>{};
  auto buffer = std::vector<std::uint8_t>(8, 0);

  nacar::id_detail::fillRandom(buffer, [&requests](
                                           std::span<std::uint8_t> bytes) {
    requests.push_back(bytes.size());
    const auto count = std::min<std::size_t>(bytes.size(), 7);
    std::ranges::fill(bytes.first(count), std::uint8_t{0x5A});
    return nacar::id_detail::RandomRead{.count =
                                            static_cast<std::ptrdiff_t>(count),
                                        .error = 0};
  });

  CHECK(requests == std::vector<std::size_t>{8, 1});
  CHECK(std::ranges::count(buffer, std::uint8_t{0x5A}) == 8);
}

TEST_CASE("fillRandom never calls the reader for an empty span")
{
  auto calls = std::size_t{0};
  const auto empty = std::span<std::uint8_t>{};

  nacar::id_detail::fillRandom(empty, [&calls](std::span<std::uint8_t>) {
    ++calls;
    return nacar::id_detail::RandomRead{.count = 0, .error = 0};
  });

  CHECK(calls == 0);
}

TEST_CASE("fillRandom keeps a successful read even when errno still says EINTR")
{
  auto requests = std::vector<std::size_t>{};
  auto buffer = std::vector<std::uint8_t>(3, 0);

  const auto reader = [&requests](std::span<std::uint8_t> bytes) {
    requests.push_back(bytes.size());
    std::ranges::fill(bytes, std::uint8_t{0x5A});
    const auto error = requests.size() == 1 ? EINTR : 0;
    return nacar::id_detail::RandomRead{.count = static_cast<std::ptrdiff_t>(
                                            bytes.size()),
                                        .error = error};
  };
  nacar::id_detail::fillRandom(buffer, reader);

  CHECK(requests == std::vector<std::size_t>{3});
  CHECK(std::ranges::count(buffer, std::uint8_t{0x5A}) == 3);
}
