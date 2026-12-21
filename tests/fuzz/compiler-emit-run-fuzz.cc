#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "runtime-vm-fuzz-support.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto source = std::string(data, data + size);
  const auto parsed = nacar::syntax::parse(source);
  if (!parsed.has_value()) {
    return 0;
  }
  const auto checked = nacar::check::check(*parsed);
  if (!checked.has_value()) {
    nacar::fuzz::require(
        nacar::fuzz::hasPrefix(checked.error(), "check.too-many-"));
    return 0;
  }
  const auto emitted = nacar::emit::emitProgram(*parsed, *checked);
  if (!emitted.has_value()) {
    nacar::fuzz::require(nacar::fuzz::hasPrefix(emitted.error(), "emit."));
    return 0;
  }
  const auto encoded = nacar::vm::encodeBlob(*emitted);
  nacar::fuzz::require(encoded.has_value());
  auto machine = nacar::vm::loadBlob(*encoded);
  nacar::fuzz::require(machine.has_value());
  nacar::fuzz::exerciseMachine(**machine, *encoded);
  return 0;
}
