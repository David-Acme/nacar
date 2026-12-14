#include "base/id/secure-random.hxx"

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>

namespace nacar::id_detail
{
void fillRandom(std::span<std::uint8_t> bytes, const ReadRandom& read)
{
  auto filled = std::size_t{0};
  while (filled < bytes.size()) {
    const auto result = read(bytes.subspan(filled));
    if (result.count < 0 && result.error == EINTR) {
      continue;
    }
    const auto remaining = static_cast<std::ptrdiff_t>(bytes.size() - filled);
    if (result.count <= 0 || result.count > remaining) {
      std::abort();
    }
    filled += static_cast<std::size_t>(result.count);
  }
}
}
