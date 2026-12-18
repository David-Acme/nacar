#pragma once

#include "runtime/vm/program.hxx"

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <span>
#include <vector>

namespace nacar::vm
{
inline constexpr std::uint16_t BLOB_VERSION = 4;
inline constexpr std::size_t BLOB_HEADER_BYTES = 16;
inline constexpr std::size_t BLOB_SECTION_COUNT = 7;
inline constexpr std::size_t BLOB_SECTION_ENTRY_BYTES = 12;
inline constexpr std::size_t BLOB_SLOT_BYTES = 8;
inline constexpr std::size_t BLOB_CONSTANT_BYTES = 16;
inline constexpr std::size_t BLOB_INSTRUCTION_BYTES = 8;
inline constexpr std::size_t BLOB_BINDING_BYTES = 20;
inline constexpr std::size_t BLOB_DEPENDENCY_BYTES = 4;
inline constexpr std::size_t BLOB_ELEMENT_BYTES = 16;

Result<std::vector<std::uint8_t>> encodeBlob(const Program& program);
Result<Program> decodeBlob(std::span<const std::uint8_t> bytes);
}
