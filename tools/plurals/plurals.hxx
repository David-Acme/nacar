#pragma once

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::plural_pack
{
Result<std::vector<std::uint8_t>> packPlurals(std::string_view cardinalXml,
                                              std::string_view ordinalXml);
}
