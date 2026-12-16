#include "runtime/vm/loader.hxx"

#include "runtime/vm/blob.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/verifier.hxx"

#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
#include <tl/expected.hpp>
#include <utility>

namespace nacar::vm
{
Result<std::unique_ptr<Machine>> loadBlob(std::span<const std::uint8_t> bytes)
{
  auto program = decodeBlob(bytes);
  if (!program) {
    return tl::unexpected(program.error());
  }
  auto verified = verifyProgram(*program);
  if (!verified) {
    return tl::unexpected(verified.error());
  }
  auto machine =
      std::make_unique<Machine>(std::move(*program), std::move(*verified));
  if (auto started = machine->start(); !started) {
    return tl::unexpected(started.error());
  }
  return machine;
}
}
