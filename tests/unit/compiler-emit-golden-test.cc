#include "compiler/check/check.hxx"
#include "compiler/emit/emit.hxx"
#include "compiler/syntax/parser.hxx"
#include "compilerEmitGoldenFiles.hxx"
#include "embedded-file.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/loader.hxx"
#include "runtime/vm/machine.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/vm-errors.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <ios>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::vm::Machine;
using nacar::vm::Program;
using nacar::vm::ValueType;

std::string textOf(std::span<const std::uint8_t> bytes)
{
  auto text = std::string(bytes.size(), '\0');
  std::memcpy(text.data(), bytes.data(), bytes.size());
  return text;
}

std::string stemOf(std::string_view name)
{
  return std::string{name.substr(0, name.rfind('.'))};
}

std::string_view extensionOf(std::string_view name)
{
  return name.substr(name.rfind('.'));
}

const nacar::test::EmbeddedFile*
findExpected(std::span<const nacar::test::EmbeddedFile> files,
             std::string_view stem)
{
  for (const auto& file : files) {
    if (extensionOf(file.name) == ".values" && stemOf(file.name) == stem) {
      return &file;
    }
  }
  return nullptr;
}

void writeBlob(std::string_view stem, const std::vector<std::uint8_t>& bytes)
{
  const auto* directory = std::getenv("NACAR_EMIT_BLOB_OUT");
  if (directory == nullptr) {
    return;
  }
  auto stream =
      std::ofstream{std::string{directory} + "/" + std::string{stem} + ".blob",
                    std::ios::binary};
  for (const auto byte : bytes) {
    stream.put(static_cast<char>(byte));
  }
}

void writeActual(std::string_view stem, const std::string& actual)
{
  const auto* directory = std::getenv("NACAR_EMIT_GOLDEN_OUT");
  if (directory == nullptr) {
    return;
  }
  auto stream = std::ofstream{std::string{directory} + "/" + std::string{stem} +
                              ".values"};
  stream << actual;
}

std::string hexColor(std::uint32_t value)
{
  constexpr auto DIGITS = std::string_view{"0123456789ABCDEF"};
  auto text = std::string{"#"};
  for (auto digit = std::uint32_t{8}; digit > 0; --digit) {
    text.push_back(DIGITS[(value >> (4U * (digit - 1U))) & 0xFU]);
  }
  return text;
}

std::string slotLine(const Machine& machine, const Program& program,
                     std::uint32_t slot)
{
  const auto type = program.slotTypes[slot];
  auto value = std::string{};
  if (type == ValueType::string) {
    const auto text = machine.text(slot);
    REQUIRE(text.has_value());
    value = "\"" + std::string{*text} + "\"";
  }
  else if (type == ValueType::color) {
    const auto color = machine.color(slot);
    REQUIRE(color.has_value());
    value = hexColor(*color);
  }
  else {
    const auto number = machine.number(slot);
    REQUIRE(number.has_value());
    if (type == ValueType::boolean) {
      value = *number != 0 ? "true" : "false";
    }
    else {
      value = std::to_string(*number);
    }
  }
  return "s" + std::to_string(slot) + " " +
         std::string{nacar::vm::nameOf(type)} + " " + value + "\n";
}

std::string dumpSlots(const Machine& machine, const Program& program)
{
  auto text = std::string{};
  for (auto slot = std::uint32_t{0}; slot < program.slotTypes.size(); ++slot) {
    text += slotLine(machine, program, slot);
  }
  return text;
}

std::string writeAllSources(Machine& machine, const Program& program)
{
  auto written = std::vector<bool>(program.slotTypes.size(), false);
  for (const auto& binding : program.bindings) {
    written[binding.target] = true;
  }
  auto text = std::string{};
  REQUIRE(machine.begin().has_value());
  for (auto slot = std::uint32_t{0}; slot < program.slotTypes.size(); ++slot) {
    if (program.groups[slot] != slot || written[slot]) {
      continue;
    }
    const auto name = "s" + std::to_string(slot);
    switch (program.slotTypes[slot]) {
      case ValueType::boolean: {
        const auto value = slot % 2 == 0;
        REQUIRE(machine.writeBool(slot, value).has_value());
        text += "write " + name + " bool " + (value ? "true" : "false") + "\n";
        break;
      }
      case ValueType::length: {
        const auto value = static_cast<std::int64_t>(slot + 1) * 2000000;
        REQUIRE(machine.writeLength(slot, value).has_value());
        text += "write " + name + " length " + std::to_string(value) + "\n";
        break;
      }
      case ValueType::duration: {
        const auto value = static_cast<std::int64_t>(slot + 1) * 1000;
        REQUIRE(machine.writeDuration(slot, value).has_value());
        text += "write " + name + " duration " + std::to_string(value) + "\n";
        break;
      }
      case ValueType::color: {
        const auto value = std::uint32_t{0x10203040} + slot;
        REQUIRE(machine.writeColor(slot, value).has_value());
        text += "write " + name + " color " + hexColor(value) + "\n";
        break;
      }
      case ValueType::string: {
        const auto value = "w" + std::to_string(slot);
        REQUIRE(machine.writeString(slot, value).has_value());
        text.append("write ")
            .append(name)
            .append(" string \"")
            .append(value)
            .append("\"\n");
        break;
      }
    }
  }
  const auto changed = machine.commit();
  REQUIRE(changed.has_value());
  text += "changed";
  for (const auto slot : *changed) {
    text += " " + std::to_string(slot);
  }
  return text + "\n";
}

std::string dumpProgram(const nacar::Result<Program>& emitted)
{
  REQUIRE(emitted.has_value());
  const auto& program = *emitted;
  const auto bytes = nacar::vm::encodeBlob(program);
  REQUIRE(bytes.has_value());
  auto machine = nacar::vm::loadBlob(*bytes);
  REQUIRE(machine.has_value());
  auto text = "outcome program\nslots " +
              std::to_string(program.slotTypes.size()) + "\nbindings " +
              std::to_string(program.bindings.size()) + "\n";
  text += "before\n" + dumpSlots(**machine, program);
  text += "after\n";
  text += writeAllSources(**machine, program);
  text += dumpSlots(**machine, program);
  return text;
}
}

TEST_CASE("valid .nac inputs load and produce the expected values",
          "[compiler-emit][golden]")
{
  const auto files = nacar::test::compilerEmitGoldenFiles();
  auto sources = std::size_t{0};
  for (const auto& file : files) {
    if (extensionOf(file.name) != ".nac") {
      continue;
    }
    ++sources;
    const auto stem = stemOf(file.name);
    INFO("golden input " << file.name);
    const auto source = textOf(file.bytes);
    const auto parsed = nacar::syntax::parse(source);
    REQUIRE(parsed.has_value());
    const auto checked = nacar::check::check(*parsed);
    REQUIRE(checked.has_value());
    const auto emitted = nacar::emit::emitProgram(*parsed, *checked);
    const auto actual =
        emitted.has_value()
            ? dumpProgram(emitted)
            : "outcome error " + std::string{emitted.error().definition->code} +
                  "\n";
    writeActual(stem, actual);
    if (emitted.has_value()) {
      const auto bytes = nacar::vm::encodeBlob(*emitted);
      REQUIRE(bytes.has_value());
      writeBlob(stem, *bytes);
    }
    const auto* expected = findExpected(files, stem);
    CHECK(expected != nullptr);
    if (expected != nullptr) {
      CHECK(textOf(expected->bytes) == actual);
    }
  }
  CHECK(sources >= 20);
}

TEST_CASE("an initializer is a derived binding and refuses host writes",
          "[compiler-emit][machine]")
{
  const auto source = std::string{R"(export component Holder {
    in property enabled: bool
    property total: length = 5dp
}
)"};
  const auto parsed = nacar::syntax::parse(source);
  REQUIRE(parsed.has_value());
  const auto checked = nacar::check::check(*parsed);
  REQUIRE(checked.has_value());
  const auto emitted = nacar::emit::emitProgram(*parsed, *checked);
  REQUIRE(emitted.has_value());
  REQUIRE(emitted->bindings.size() == 1);
  const auto slot = emitted->bindings.front().target;
  const auto bytes = nacar::vm::encodeBlob(*emitted);
  REQUIRE(bytes.has_value());
  auto machine = nacar::vm::loadBlob(*bytes);
  REQUIRE(machine.has_value());
  (*machine)->start();
  const auto before = (*machine)->number(slot);
  REQUIRE(before.has_value());
  const auto refused = (*machine)->writeLength(slot, *before + 7);
  REQUIRE(!refused.has_value());
  CHECK(nacar::is(refused.error(), nacar::vm_errors::NOT_A_SOURCE));
  CHECK(*(*machine)->number(slot) == *before);
}
