#include "base/id/secure-random.hxx"

#include <cerrno>
#include <cstdint>
#include <span>
#include <sys/random.h>

namespace nacar::id_detail
{
namespace
{
RandomRead readKernelRandom(std::span<std::uint8_t> bytes)
{
  const auto count = getrandom(bytes.data(), bytes.size(), 0);
  return RandomRead{.count = count, .error = errno};
}
}

void fillSecureRandom(std::span<std::uint8_t> bytes)
{
  fillRandom(bytes, readKernelRandom);
}
}
