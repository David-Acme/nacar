#include "base/id/secure-random.hxx"

#include <CommonCrypto/CommonCryptoError.h>
#include <CommonCrypto/CommonRandom.h>
#include <cstddef>
#include <cstdint>
#include <span>

namespace nacar::id_detail
{
namespace
{
RandomRead readSystemRandom(std::span<std::uint8_t> bytes)
{
  const auto status = CCRandomGenerateBytes(bytes.data(), bytes.size());
  if (status == kCCSuccess) {
    return RandomRead{.count = static_cast<std::ptrdiff_t>(bytes.size()),
                      .error = 0};
  }
  return RandomRead{.count = -1, .error = status};
}
}

void fillSecureRandom(std::span<std::uint8_t> bytes)
{
  fillRandom(bytes, readSystemRandom);
}
}
