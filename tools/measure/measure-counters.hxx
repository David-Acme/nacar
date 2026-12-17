#pragma once

#include <cstdint>
#include <map>
#include <nacar/base/error/result.hxx>
#include <string_view>

namespace nacar::measure
{
using WakeupSample = std::map<std::uint64_t, std::uint64_t>;

Result<std::uint64_t> parseSwitchCount(std::string_view status);
Result<std::uint64_t> wakeupDelta(const WakeupSample& before,
                                  const WakeupSample& after);
}
