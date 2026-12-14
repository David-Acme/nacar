#pragma once

#include <cstdint>
#include <span>

namespace nacar::id_detail
{
void fillSecureRandom(std::span<std::uint8_t> bytes);
}
