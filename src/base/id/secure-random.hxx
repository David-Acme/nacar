#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>

namespace nacar::id_detail
{
struct RandomRead
{
  std::ptrdiff_t count;
  int error;
};

using ReadRandom = std::function<RandomRead(std::span<std::uint8_t>)>;

void fillRandom(std::span<std::uint8_t> bytes, const ReadRandom& read);
void fillSecureRandom(std::span<std::uint8_t> bytes);
}
