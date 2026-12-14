#include "base/id/secure-random.hxx"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <sys/random.h>

namespace nacar::id_detail
{
void fillSecureRandom(std::span<std::uint8_t> bytes)
{
  auto filled = std::size_t{0};
  while (filled < bytes.size()) {
    const auto count =
        getrandom(bytes.data() + filled, bytes.size() - filled, 0);
    if (count < 0) {
      if (errno == EINTR) {
        continue;
      }
      std::abort();
    }
    filled += static_cast<std::size_t>(count);
  }
}
}
