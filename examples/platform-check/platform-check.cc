#include "base/id/secure-random.hxx"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fmt/base.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/id/uuid7.hxx>
#include <nacar/base/time/clock.hxx>
#include <nacar/base/time/instant.hxx>
#include <nacar/base/time/time-zone.hxx>
#include <nacar/nacar.hxx>
#include <string_view>

namespace
{
constexpr std::string_view PLATFORM = NACAR_PLATFORM_CHECK_PLATFORM;
constexpr std::string_view COMPILER = NACAR_PLATFORM_CHECK_COMPILER;
constexpr std::string_view STANDARD_LIBRARY =
    NACAR_PLATFORM_CHECK_STANDARD_LIBRARY;
constexpr std::size_t RANDOM_BYTES = 32;

int report(const nacar::Error& error)
{
  fmt::print(stderr, "nacar-platform-check: {}: {}\n",
             error.definition->message, error.detail);
  return EXIT_FAILURE;
}
}

int main()
{
  const auto clock = nacar::SystemClock{};
  const auto utc = nacar::formatInstant(clock.now());
  if (!utc) {
    return report(utc.error());
  }

  const auto uuid = nacar::Uuid7::generate(clock);
  const auto parsed = nacar::Uuid7::parse(uuid.toString());
  if (!parsed) {
    return report(parsed.error());
  }
  if (*parsed != uuid) {
    fmt::print(stderr,
               "nacar-platform-check: UUIDv7 text does not parse back\n");
    return EXIT_FAILURE;
  }

  auto random = std::array<std::uint8_t, RANDOM_BYTES>{};
  nacar::id_detail::fillSecureRandom(random);
  if (std::ranges::all_of(random,
                          [](std::uint8_t value) { return value == 0; })) {
    fmt::print(stderr,
               "nacar-platform-check: secure random bytes are all zero\n");
    return EXIT_FAILURE;
  }

  const auto current = nacar::version();
  fmt::print("nacar={}.{}.{}\n", current.major, current.minor, current.patch);
  fmt::print("platform={}\n", PLATFORM);
  fmt::print("compiler={}\n", COMPILER);
  fmt::print("standard_library={}\n", STANDARD_LIBRARY);
  fmt::print("zone={}\n", nacar::systemTimeZone().name());
  fmt::print("utc={}\n", *utc);
  fmt::print("uuid7={}\n", uuid.toString());
  fmt::print("secure_random_bytes={}\n", random.size());
  return EXIT_SUCCESS;
}
