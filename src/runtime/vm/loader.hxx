#pragma once

#include "runtime/vm/machine.hxx"

#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>

namespace nacar::vm
{
Result<std::unique_ptr<Machine>> loadBlob(std::span<const std::uint8_t> bytes);
}
