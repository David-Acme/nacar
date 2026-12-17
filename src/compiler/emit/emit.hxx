#pragma once

#include "compiler/check/check.hxx"
#include "compiler/check/green-walk.hxx"
#include "compiler/syntax/parser.hxx"
#include "runtime/vm/program.hxx"

#include <cstdint>
#include <map>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace nacar::emit
{
Result<vm::Program> emitProgram(const syntax::ParseOutput& parsed,
                                const check::CheckOutput& checked);

class Emitter
{
public:
  Emitter(const syntax::ParseOutput& parsed, const check::CheckOutput& checked);

  Result<vm::Program> run();

private:
  struct Name
  {
    enum class Kind : std::uint8_t
    {
      none,
      property,
      opaque,
      importedValue,
      componentValue,
      element
    };

    Kind kind = Kind::none;
    std::uint32_t element = check::NO_INDEX;
    std::uint32_t local = check::NO_INDEX;
    check::Type type{};
  };

  struct Frame
  {
    std::uint32_t component = check::NO_INDEX;
    std::vector<std::uint32_t> slotBase;
    std::vector<std::uint32_t> element;
    std::uint32_t instance = check::NO_INDEX;
  };

  struct Unit
  {
    std::uint32_t frame = 0;
    std::uint32_t binding = 0;
  };

  struct Placement
  {
    std::uint32_t element = 0;
    std::uint32_t index = 0;
    std::uint32_t base = 0;
  };

  struct ProgSlotParams
  {
    std::uint32_t frame = 0;
    std::uint32_t element = 0;
    std::uint32_t local = 0;
  };

  using ConstantKey = std::tuple<std::uint8_t, std::int64_t, std::string>;
  using OwnerKey = std::pair<std::uint32_t, std::string_view>;

  Result<void> checkInput();
  Result<void> checkModel() const;
  Result<void> checkNesting(const check::Cursor& root) const;
  void buildTables();
  void indexMembers(const check::Cursor& root);
  Result<void> buildLayout();
  Result<void> layoutFrame(std::uint32_t frame);
  Result<void> expandInstance(Placement placement);
  void buildGroups();
  void buildUnits();
  bool overridden(std::uint32_t instance, std::uint32_t local) const;
  std::uint32_t progSlot(ProgSlotParams params) const;
  Result<void> markWriters();
  Result<void> emitBindings();
  Result<void> emitBinding(const Unit& unit);
  void buildMasks();
  std::uint32_t explicitBits(std::uint32_t element) const;
  void emitDefault(vm::ValueType type);
  Result<void> checkLimits() const;

  std::string_view nameText(check::Span span) const;
  std::string detailOf(check::Span span) const;
  std::optional<check::Type> propertyType(std::uint32_t element,
                                          std::uint32_t local) const;
  Result<vm::ValueType> valueTypeOf(check::Type type,
                                    vm::ValueType context) const;
  std::optional<std::pair<std::uint32_t, check::Type>>
  findProperty(std::uint32_t element, std::string_view name) const;
  bool isOpaque(std::uint32_t element) const;
  Name resolveHead(std::uint32_t element, std::string_view text);
  Result<Name> resolveMember(const Name& current, std::string_view text);
  Result<Name> resolvePath(std::uint32_t element, const check::Cursor& node);

  Result<check::Type> typeOf(std::uint32_t element, const check::Cursor& node);
  Result<check::Type> typeOfBinary(std::uint32_t element,
                                   const check::Cursor& node);

  Result<vm::ValueType> emitExpression(std::uint32_t element,
                                       const check::Cursor& node,
                                       vm::ValueType context);
  Result<vm::ValueType> emitLiteral(const check::Cursor& node,
                                    vm::ValueType context);
  Result<vm::ValueType> emitName(std::uint32_t element,
                                 const check::Cursor& node);
  Result<vm::ValueType> emitUnary(std::uint32_t element,
                                  const check::Cursor& node,
                                  vm::ValueType context);
  Result<vm::ValueType> emitBinary(std::uint32_t element,
                                   const check::Cursor& node,
                                   vm::ValueType context);
  Result<vm::ValueType> emitConditional(std::uint32_t element,
                                        const check::Cursor& node,
                                        vm::ValueType context);

  void push(vm::Opcode opcode, vm::ValueType type, std::uint32_t operand,
            std::int64_t stackDelta);
  std::uint32_t constantIndex(vm::Constant constant);
  std::uint32_t here() const;
  void patch(std::uint32_t instruction, std::uint32_t target);

  const syntax::ParseOutput& parsed_;
  const check::CheckOutput& checked_;
  const check::SemanticModel& model_;
  std::string source_;
  std::unordered_map<std::uint32_t, std::uint32_t> bindingAt_;
  std::map<OwnerKey, std::uint32_t> idOwner_;
  std::map<OwnerKey, std::uint32_t> propertyOwner_;
  std::vector<std::optional<check::Cursor>> members_;
  std::vector<std::vector<check::Cursor>> conditions_;
  std::vector<check::Cursor> conditionStack_;
  std::vector<vm::ValueType> slotTypes_;
  std::vector<std::vector<std::uint32_t>> componentElements_;
  std::vector<std::vector<std::uint32_t>> bindingsOf_;
  std::vector<std::vector<std::uint32_t>> boundLocals_;
  std::vector<std::uint32_t> localIndex_;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> slotOwner_;
  std::vector<Frame> frames_;
  std::vector<std::uint32_t> expanding_;
  std::vector<Unit> units_;
  std::vector<std::uint32_t> programGroup_;
  std::uint32_t activeFrame_ = 0;
  Result<void> deferred_;
  std::vector<bool> hasAssignment_;
  std::vector<bool> explicit_;
  vm::Program program_;
  std::map<ConstantKey, std::uint32_t> constantIndex_;
  std::int64_t depth_ = 0;
  std::int64_t maxDepth_ = 0;
};
}
