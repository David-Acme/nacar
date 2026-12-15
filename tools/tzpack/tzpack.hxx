#pragma once

#include <cstdint>
#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::tzpack
{
Result<std::vector<std::uint8_t>>
packZoneTree(const std::filesystem::path& root, std::string_view version);
}
