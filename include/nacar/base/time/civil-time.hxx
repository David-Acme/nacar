#pragma once

#include <chrono>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace nacar
{
using CivilTime = std::chrono::hh_mm_ss<std::chrono::minutes>;

Result<CivilTime> parseCivilTime(std::string_view text);
Result<std::string> formatCivilTime(CivilTime time);
}
