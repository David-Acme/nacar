#include "runtime-vm-fuzz-support.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto bytes = std::span<const std::uint8_t>{data, size};
  const auto decoded = nacar::vm::decodeBlob(bytes);
  if (!decoded.has_value()) {
    nacar::fuzz::require(nacar::fuzz::hasPrefix(decoded.error(), "vm."));
    return 0;
  }
  const auto encoded = nacar::vm::encodeBlob(*decoded);
  if (!encoded.has_value()) {
    nacar::fuzz::require(nacar::fuzz::hasPrefix(encoded.error(), "vm."));
    return 0;
  }
  const auto redecoded = nacar::vm::decodeBlob(*encoded);
  nacar::fuzz::require(redecoded.has_value());
  const auto reencoded = nacar::vm::encodeBlob(*redecoded);
  nacar::fuzz::require(reencoded.has_value() && *reencoded == *encoded);

  auto machine = nacar::vm::loadBlob(*encoded);
  if (!machine.has_value()) {
    nacar::fuzz::require(nacar::fuzz::hasPrefix(machine.error(), "vm."));
    return 0;
  }
  nacar::fuzz::exerciseMachine(**machine, *encoded);
  return 0;
}
