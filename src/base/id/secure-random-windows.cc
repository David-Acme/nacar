#include "base/id/secure-random.hxx"

#include <windows.h>

#include <algorithm>
#include <bcrypt.h>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

namespace nacar::id_detail
{
namespace
{
constexpr auto MAX_CHUNK =
    std::size_t{std::numeric_limits<unsigned long>::max()};

RandomRead readSystemRandom(std::span<std::uint8_t> bytes)
{
  const auto chunk = std::min(bytes.size(), MAX_CHUNK);
  const auto status =
      BCryptGenRandom(nullptr, bytes.data(), static_cast<unsigned long>(chunk),
                      BCRYPT_USE_SYSTEM_PREFERRED_RNG);
  if (BCRYPT_SUCCESS(status)) {
    return RandomRead{.count = static_cast<std::ptrdiff_t>(chunk), .error = 0};
  }
  return RandomRead{.count = -1, .error = static_cast<int>(status)};
}
}

void fillSecureRandom(std::span<std::uint8_t> bytes)
{
  fillRandom(bytes, readSystemRandom);
}
}
