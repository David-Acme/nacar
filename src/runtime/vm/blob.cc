#include "runtime/vm/blob.hxx"

#include "runtime/catalog/element-catalog.hxx"
#include "runtime/vm/program.hxx"
#include "runtime/vm/vm-errors.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <string>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::vm
{
namespace
{
constexpr auto MAGIC = std::array<std::uint8_t, 4>{'S', '3', 'B', 'C'};
constexpr auto TABLE_END =
    BLOB_HEADER_BYTES + BLOB_SECTION_COUNT * BLOB_SECTION_ENTRY_BYTES;

static_assert(TABLE_END + MAX_SLOTS * BLOB_SLOT_BYTES +
                      MAX_CONSTANTS * BLOB_CONSTANT_BYTES + MAX_STRING_BYTES +
                      MAX_CODE_INSTRUCTIONS * BLOB_INSTRUCTION_BYTES +
                      MAX_BINDINGS * BLOB_BINDING_BYTES +
                      MAX_DEPENDENCIES * BLOB_DEPENDENCY_BYTES +
                      MAX_ELEMENTS * BLOB_ELEMENT_BYTES <=
                  MAX_BLOB_BYTES,
              "every count at its limit fits the blob byte limit");

enum class SectionKind : std::uint8_t
{
  slots = 1,
  constants = 2,
  strings = 3,
  code = 4,
  bindings = 5,
  dependencies = 6,
  elements = 7
};

struct Section
{
  std::size_t offset = 0;
  std::size_t size = 0;
};

using Sections = std::array<Section, BLOB_SECTION_COUNT>;

void putU8(std::vector<std::uint8_t>& out, std::uint8_t value)
{
  out.push_back(value);
}

void putU16(std::vector<std::uint8_t>& out, std::uint16_t value)
{
  out.push_back(static_cast<std::uint8_t>(value & 0xFFU));
  out.push_back(static_cast<std::uint8_t>(value >> 8U));
}

void putU32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
  for (auto shift = 0U; shift < 32U; shift += 8U) {
    out.push_back(static_cast<std::uint8_t>(value >> shift));
  }
}

void putU64(std::vector<std::uint8_t>& out, std::uint64_t value)
{
  for (auto shift = 0U; shift < 64U; shift += 8U) {
    out.push_back(static_cast<std::uint8_t>(value >> shift));
  }
}

std::uint16_t getU16(std::span<const std::uint8_t> bytes, std::size_t at)
{
  return static_cast<std::uint16_t>(std::uint32_t{bytes[at]} |
                                    (std::uint32_t{bytes[at + 1]} << 8U));
}

std::uint32_t getU32(std::span<const std::uint8_t> bytes, std::size_t at)
{
  auto value = std::uint32_t{0};
  for (auto index = std::size_t{0}; index < 4; ++index) {
    value |= std::uint32_t{bytes[at + index]} << (8U * index);
  }
  return value;
}

std::uint64_t getU64(std::span<const std::uint8_t> bytes, std::size_t at)
{
  auto value = std::uint64_t{0};
  for (auto index = std::size_t{0}; index < 8; ++index) {
    value |= std::uint64_t{bytes[at + index]} << (8U * index);
  }
  return value;
}

bool isValueTypeTag(std::uint8_t tag)
{
  return tag >= static_cast<std::uint8_t>(ValueType::boolean) &&
         tag <= static_cast<std::uint8_t>(ValueType::color);
}

bool isOpcodeTag(std::uint8_t tag)
{
  return tag >= static_cast<std::uint8_t>(Opcode::pushConstant) &&
         tag <= static_cast<std::uint8_t>(Opcode::jumpIfFalse);
}

Result<void> checkCount(std::size_t count, std::size_t limit,
                        const ErrorDefinition& code)
{
  if (count > limit) {
    return fail(code, std::to_string(count) + " entries");
  }
  return {};
}

Result<Sections> readSections(std::span<const std::uint8_t> bytes)
{
  auto sections = Sections{};
  for (auto index = std::size_t{0}; index < BLOB_SECTION_COUNT; ++index) {
    const auto at = BLOB_HEADER_BYTES + index * BLOB_SECTION_ENTRY_BYTES;
    if (getU32(bytes, at) != index + 1) {
      return fail(vm_errors::BAD_SECTION_TABLE);
    }
    const auto offset = std::size_t{getU32(bytes, at + 4)};
    const auto size = std::size_t{getU32(bytes, at + 8)};
    if (offset < TABLE_END || offset > bytes.size() ||
        size > bytes.size() - offset) {
      return fail(vm_errors::TRUNCATED_SECTION,
                  "section " + std::to_string(index + 1));
    }
    sections.at(index) = Section{.offset = offset, .size = size};
  }
  return sections;
}

Result<void> checkSectionSizes(const Sections& sections)
{
  const auto entry =
      std::array<std::size_t, BLOB_SECTION_COUNT>{BLOB_SLOT_BYTES,
                                                  BLOB_CONSTANT_BYTES,
                                                  1,
                                                  BLOB_INSTRUCTION_BYTES,
                                                  BLOB_BINDING_BYTES,
                                                  BLOB_DEPENDENCY_BYTES,
                                                  BLOB_ELEMENT_BYTES};
  for (auto index = std::size_t{0}; index < BLOB_SECTION_COUNT; ++index) {
    if (sections.at(index).size % entry.at(index) != 0) {
      return fail(vm_errors::BAD_SECTION_SIZE,
                  "section " + std::to_string(index + 1));
    }
  }
  if (auto checked = checkCount(sections[0].size / BLOB_SLOT_BYTES, MAX_SLOTS,
                                vm_errors::TOO_MANY_SLOTS);
      !checked) {
    return checked;
  }
  if (auto checked = checkCount(sections[1].size / BLOB_CONSTANT_BYTES,
                                MAX_CONSTANTS, vm_errors::TOO_MANY_CONSTANTS);
      !checked) {
    return checked;
  }
  if (auto checked = checkCount(sections[2].size, MAX_STRING_BYTES,
                                vm_errors::TOO_MANY_STRING_BYTES);
      !checked) {
    return checked;
  }
  if (auto checked =
          checkCount(sections[3].size / BLOB_INSTRUCTION_BYTES,
                     MAX_CODE_INSTRUCTIONS, vm_errors::TOO_MANY_INSTRUCTIONS);
      !checked) {
    return checked;
  }
  if (auto checked = checkCount(sections[4].size / BLOB_BINDING_BYTES,
                                MAX_BINDINGS, vm_errors::TOO_MANY_BINDINGS);
      !checked) {
    return checked;
  }
  if (auto checked =
          checkCount(sections[5].size / BLOB_DEPENDENCY_BYTES, MAX_DEPENDENCIES,
                     vm_errors::TOO_MANY_DEPENDENCIES);
      !checked) {
    return checked;
  }
  return checkCount(sections[6].size / BLOB_ELEMENT_BYTES, MAX_ELEMENTS,
                    vm_errors::TOO_MANY_ELEMENTS);
}

struct DecodeElementsParams
{
  std::span<const std::uint8_t> bytes;
  const Section& section;
  Program& program;
};

Result<void> decodeElements(DecodeElementsParams params)
{
  const auto [bytes, section, program] = params;
  const auto count = section.size / BLOB_ELEMENT_BYTES;
  const auto kinds = catalog::catalogElements().size();
  for (auto index = std::size_t{0}; index < count; ++index) {
    const auto at = section.offset + index * BLOB_ELEMENT_BYTES;
    const auto kind = std::size_t{bytes[at]};
    if (kind > kinds || bytes[at + 2] != 0 || bytes[at + 3] != 0) {
      return fail(vm_errors::BAD_ELEMENT_KIND,
                  "element " + std::to_string(index));
    }
    const auto role = bytes[at + 1];
    if (role > static_cast<std::uint8_t>(ElementRole::state)) {
      return fail(vm_errors::BAD_ELEMENT_ROLE,
                  "element " + std::to_string(index));
    }
    auto element = Element{.catalogIndex = std::nullopt,
                           .parent = getU32(bytes, at + 4),
                           .firstSlot = getU32(bytes, at + 8),
                           .explicitMask = getU32(bytes, at + 12),
                           .role = static_cast<ElementRole>(role)};
    if (kind != 0) {
      element.catalogIndex = static_cast<std::uint32_t>(kind - 1);
    }
    if (!explicitMaskFits(element)) {
      return fail(vm_errors::BAD_ELEMENT_MASK,
                  "element " + std::to_string(index));
    }
    program.elements.push_back(element);
  }
  return {};
}

Result<void> decodeSlots(std::span<const std::uint8_t> bytes,
                         const Section& section, Program& program)
{
  const auto count = section.size / BLOB_SLOT_BYTES;
  for (auto index = std::size_t{0}; index < count; ++index) {
    const auto at = section.offset + index * BLOB_SLOT_BYTES;
    if (!isValueTypeTag(bytes[at])) {
      return fail(vm_errors::BAD_TYPE_TAG, "slot " + std::to_string(index));
    }
    program.slotTypes.push_back(static_cast<ValueType>(bytes[at]));
    program.groups.push_back(getU32(bytes, at + 4));
  }
  return {};
}

Result<void> decodeConstants(std::span<const std::uint8_t> bytes,
                             const Section& constants, const Section& strings,
                             Program& program)
{
  const auto count = constants.size / BLOB_CONSTANT_BYTES;
  for (auto index = std::size_t{0}; index < count; ++index) {
    const auto at = constants.offset + index * BLOB_CONSTANT_BYTES;
    if (!isValueTypeTag(bytes[at])) {
      return fail(vm_errors::BAD_CONSTANT, "constant " + std::to_string(index));
    }
    const auto type = static_cast<ValueType>(bytes[at]);
    const auto length = std::size_t{getU32(bytes, at + 4)};
    const auto payload = getU64(bytes, at + 8);
    auto constant = Constant{.type = type, .number = 0, .text = {}};
    if (type == ValueType::string) {
      if (payload > strings.size || length > strings.size - payload) {
        return fail(vm_errors::BAD_CONSTANT,
                    "string constant " + std::to_string(index));
      }
      const auto first = strings.offset + payload;
      constant.text.reserve(length);
      for (auto byte = std::size_t{0}; byte < length; ++byte) {
        constant.text.push_back(static_cast<char>(bytes[first + byte]));
      }
    }
    else {
      if (length != 0) {
        return fail(vm_errors::BAD_CONSTANT,
                    "constant " + std::to_string(index));
      }
      if (type == ValueType::boolean && payload > 1) {
        return fail(vm_errors::BAD_CONSTANT,
                    "constant " + std::to_string(index));
      }
      constant.number = static_cast<std::int64_t>(payload);
    }
    program.constants.push_back(std::move(constant));
  }
  return {};
}

Result<void> decodeCode(std::span<const std::uint8_t> bytes,
                        const Section& section, Program& program)
{
  const auto count = section.size / BLOB_INSTRUCTION_BYTES;
  for (auto index = std::size_t{0}; index < count; ++index) {
    const auto at = section.offset + index * BLOB_INSTRUCTION_BYTES;
    if (!isOpcodeTag(bytes[at])) {
      return fail(vm_errors::BAD_OPCODE,
                  "instruction " + std::to_string(index));
    }
    if (!isValueTypeTag(bytes[at + 1])) {
      return fail(vm_errors::BAD_TYPE_TAG,
                  "instruction " + std::to_string(index));
    }
    program.code.push_back(
        Instruction{.opcode = static_cast<Opcode>(bytes[at]),
                    .type = static_cast<ValueType>(bytes[at + 1]),
                    .operand = getU32(bytes, at + 4)});
  }
  return {};
}

void decodeBindings(std::span<const std::uint8_t> bytes, const Section& section,
                    Program& program)
{
  const auto count = section.size / BLOB_BINDING_BYTES;
  for (auto index = std::size_t{0}; index < count; ++index) {
    const auto at = section.offset + index * BLOB_BINDING_BYTES;
    program.bindings.push_back(
        BindingSpec{.target = getU32(bytes, at),
                    .codeBegin = getU32(bytes, at + 4),
                    .codeCount = getU32(bytes, at + 8),
                    .dependencyBegin = getU32(bytes, at + 12),
                    .dependencyCount = getU32(bytes, at + 16)});
  }
}

void decodeDependencies(std::span<const std::uint8_t> bytes,
                        const Section& section, Program& program)
{
  const auto count = section.size / BLOB_DEPENDENCY_BYTES;
  for (auto index = std::size_t{0}; index < count; ++index) {
    program.dependencies.push_back(
        getU32(bytes, section.offset + index * BLOB_DEPENDENCY_BYTES));
  }
}
}

Result<std::vector<std::uint8_t>> encodeBlob(const Program& program)
{
  if (program.groups.size() != program.slotTypes.size()) {
    return fail(vm_errors::BAD_INDEX, "one group per slot");
  }
  if (auto checked = checkCount(program.slotTypes.size(), MAX_SLOTS,
                                vm_errors::TOO_MANY_SLOTS);
      !checked) {
    return tl::unexpected(checked.error());
  }
  if (auto checked = checkCount(program.constants.size(), MAX_CONSTANTS,
                                vm_errors::TOO_MANY_CONSTANTS);
      !checked) {
    return tl::unexpected(checked.error());
  }
  if (auto checked = checkCount(program.code.size(), MAX_CODE_INSTRUCTIONS,
                                vm_errors::TOO_MANY_INSTRUCTIONS);
      !checked) {
    return tl::unexpected(checked.error());
  }
  if (auto checked = checkCount(program.bindings.size(), MAX_BINDINGS,
                                vm_errors::TOO_MANY_BINDINGS);
      !checked) {
    return tl::unexpected(checked.error());
  }
  if (auto checked = checkCount(program.dependencies.size(), MAX_DEPENDENCIES,
                                vm_errors::TOO_MANY_DEPENDENCIES);
      !checked) {
    return tl::unexpected(checked.error());
  }
  if (auto checked = checkCount(program.elements.size(), MAX_ELEMENTS,
                                vm_errors::TOO_MANY_ELEMENTS);
      !checked) {
    return tl::unexpected(checked.error());
  }
  auto strings = std::vector<std::uint8_t>{};
  auto constants = std::vector<std::uint8_t>{};
  for (const auto& constant : program.constants) {
    putU8(constants, static_cast<std::uint8_t>(constant.type));
    putU8(constants, 0);
    putU16(constants, 0);
    if (constant.type == ValueType::string) {
      putU32(constants, static_cast<std::uint32_t>(constant.text.size()));
      putU64(constants, strings.size());
      strings.insert(strings.end(), constant.text.begin(), constant.text.end());
    }
    else {
      putU32(constants, 0);
      putU64(constants, static_cast<std::uint64_t>(constant.number));
    }
  }
  if (strings.size() > MAX_STRING_BYTES) {
    return fail(vm_errors::TOO_MANY_STRING_BYTES,
                std::to_string(strings.size()) + " bytes");
  }
  auto slots = std::vector<std::uint8_t>{};
  for (auto index = std::size_t{0}; index < program.slotTypes.size(); ++index) {
    putU8(slots, static_cast<std::uint8_t>(program.slotTypes[index]));
    putU8(slots, 0);
    putU16(slots, 0);
    putU32(slots, program.groups[index]);
  }
  auto code = std::vector<std::uint8_t>{};
  for (const auto& instruction : program.code) {
    putU8(code, static_cast<std::uint8_t>(instruction.opcode));
    putU8(code, static_cast<std::uint8_t>(instruction.type));
    putU16(code, 0);
    putU32(code, instruction.operand);
  }
  auto bindings = std::vector<std::uint8_t>{};
  for (const auto& binding : program.bindings) {
    putU32(bindings, binding.target);
    putU32(bindings, binding.codeBegin);
    putU32(bindings, binding.codeCount);
    putU32(bindings, binding.dependencyBegin);
    putU32(bindings, binding.dependencyCount);
  }
  auto dependencies = std::vector<std::uint8_t>{};
  for (const auto slot : program.dependencies) {
    putU32(dependencies, slot);
  }
  auto elements = std::vector<std::uint8_t>{};
  for (const auto& element : program.elements) {
    auto kind = std::uint8_t{0};
    if (element.catalogIndex) {
      if (*element.catalogIndex >= catalog::catalogElements().size()) {
        return fail(vm_errors::BAD_ELEMENT_KIND,
                    std::to_string(*element.catalogIndex));
      }
      kind = static_cast<std::uint8_t>(*element.catalogIndex + 1);
    }
    if (!explicitMaskFits(element)) {
      return fail(vm_errors::BAD_ELEMENT_MASK,
                  std::to_string(element.explicitMask));
    }
    putU8(elements, kind);
    putU8(elements, static_cast<std::uint8_t>(element.role));
    putU16(elements, 0);
    putU32(elements, element.parent);
    putU32(elements, element.firstSlot);
    putU32(elements, element.explicitMask);
  }
  const std::array<const std::vector<std::uint8_t>*, BLOB_SECTION_COUNT>
      payloads{&slots,    &constants,    &strings, &code,
               &bindings, &dependencies, &elements};
  auto total = TABLE_END;
  for (const auto* payload : payloads) {
    total += payload->size();
  }
  auto out = std::vector<std::uint8_t>{};
  out.reserve(total);
  out.insert(out.end(), MAGIC.begin(), MAGIC.end());
  putU16(out, BLOB_VERSION);
  putU16(out, static_cast<std::uint16_t>(BLOB_SECTION_COUNT));
  putU32(out, static_cast<std::uint32_t>(total));
  putU32(out, 0);
  auto offset = TABLE_END;
  for (auto index = std::size_t{0}; index < BLOB_SECTION_COUNT; ++index) {
    putU32(out, static_cast<std::uint32_t>(index + 1));
    putU32(out, static_cast<std::uint32_t>(offset));
    putU32(out, static_cast<std::uint32_t>(payloads.at(index)->size()));
    offset += payloads.at(index)->size();
  }
  for (const auto* payload : payloads) {
    out.insert(out.end(), payload->begin(), payload->end());
  }
  return out;
}

Result<Program> decodeBlob(std::span<const std::uint8_t> bytes)
{
  if (bytes.size() > MAX_BLOB_BYTES) {
    return fail(vm_errors::BLOB_TOO_LARGE,
                std::to_string(bytes.size()) + " bytes");
  }
  if (bytes.size() < TABLE_END) {
    return fail(vm_errors::TRUNCATED_BLOB);
  }
  if (!std::equal(MAGIC.begin(), MAGIC.end(), bytes.begin())) {
    return fail(vm_errors::BAD_MAGIC);
  }
  if (getU16(bytes, 4) != BLOB_VERSION) {
    return fail(vm_errors::BAD_VERSION, std::to_string(getU16(bytes, 4)));
  }
  if (getU16(bytes, 6) != BLOB_SECTION_COUNT) {
    return fail(vm_errors::BAD_SECTION_TABLE);
  }
  const auto total = std::size_t{getU32(bytes, 8)};
  if (total > bytes.size()) {
    return fail(vm_errors::TRUNCATED_BLOB);
  }
  if (total != bytes.size()) {
    return fail(vm_errors::BAD_SECTION_TABLE, "trailing bytes");
  }
  auto sections = readSections(bytes);
  if (!sections) {
    return tl::unexpected(sections.error());
  }
  if (auto sized = checkSectionSizes(*sections); !sized) {
    return tl::unexpected(sized.error());
  }
  auto program = Program{};
  if (auto decoded = decodeSlots(bytes, (*sections)[0], program); !decoded) {
    return tl::unexpected(decoded.error());
  }
  if (auto decoded =
          decodeConstants(bytes, (*sections)[1], (*sections)[2], program);
      !decoded) {
    return tl::unexpected(decoded.error());
  }
  if (auto decoded = decodeCode(bytes, (*sections)[3], program); !decoded) {
    return tl::unexpected(decoded.error());
  }
  decodeBindings(bytes, (*sections)[4], program);
  decodeDependencies(bytes, (*sections)[5], program);
  if (auto decoded =
          decodeElements(DecodeElementsParams{.bytes = bytes,
                                              .section = (*sections)[6],
                                              .program = program});
      !decoded) {
    return tl::unexpected(decoded.error());
  }
  return program;
}
}
