#pragma once

#include "compiler/check/check.hxx"
#include "compiler/check/green-walk.hxx"
#include "compiler/syntax/green.hxx"
#include "compiler/syntax/parser.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace nacar::check
{
enum class NameKind : std::uint8_t
{
  id,
  property,
  callable,
  model
};

struct NameKey
{
  std::uint32_t scope = 0;
  NameKind kind = NameKind::id;
  std::string_view name;

  friend bool operator==(const NameKey&, const NameKey&) = default;
};

struct NameKeyHash
{
  std::size_t operator()(const NameKey& key) const noexcept;
};

enum class FileNameKind : std::uint8_t
{
  component,
  state,
  importName
};

struct FileName
{
  FileNameKind kind = FileNameKind::component;
  std::uint32_t index = NO_INDEX;
};

enum class PendingKind : std::uint8_t
{
  condition,
  assignment,
  initializer,
  twoWay,
  animation
};

struct Pending
{
  PendingKind kind = PendingKind::condition;
  std::uint32_t element = NO_INDEX;
  std::uint32_t property = NO_INDEX;
  std::uint32_t local = NO_INDEX;
  Cursor member;
  std::uint32_t chainBegin = 0;
  std::uint32_t chainCount = 0;
  std::uint32_t readBegin = 0;
  std::uint32_t readCount = 0;
};

struct Declaration
{
  std::uint32_t component = NO_INDEX;
  Cursor node;
};

struct BodyContext
{
  std::uint32_t component = NO_INDEX;
  std::uint32_t element = NO_INDEX;
  bool topLevel = false;
  bool state = false;
};

struct Scope
{
  std::uint32_t component = NO_INDEX;
  std::uint32_t element = NO_INDEX;
  bool state = false;
};

enum class ResolvedKind : std::uint8_t
{
  none,
  element,
  property,
  opaqueMember,
  importedValue,
  componentValue
};

struct Resolved
{
  ResolvedKind kind = ResolvedKind::none;
  std::uint32_t element = NO_INDEX;
  std::uint32_t local = NO_INDEX;
  Type type{};
  bool builtin = false;
  Qualifier qualifier = Qualifier::none;
};

struct PropertyRef
{
  std::uint32_t local = NO_INDEX;
  Type type{};
  bool builtin = false;
  Qualifier qualifier = Qualifier::none;
};

struct BindEvent
{
  std::uint32_t slot = NO_INDEX;
  Span span{};
};

std::optional<Cursor> firstIdentifier(const Cursor& node);
std::optional<Cursor> identifierAfterToken(const Cursor& node,
                                           syntax::TokenKind token);
std::optional<Cursor> firstExpression(const Cursor& node);
std::uint32_t itemBase(bool state);
bool isHandlerName(std::string_view name);
std::string handlerSignalName(std::string_view name);

class Checker
{
public:
  explicit Checker(const syntax::ParseOutput& parsed);

  Result<CheckOutput> run();

private:
  Result<void> declareFile();
  Result<void> declareImport(const Cursor& node);
  Result<void> declareComponent(const Cursor& node);
  Result<void> walkComponent(const Declaration& declaration);
  Result<void> walkBody(const BodyContext& context, const Cursor& node);
  Result<void> walkMember(const BodyContext& context, const Cursor& member);
  Result<void> declareProperty(const BodyContext& context,
                               const Cursor& member);
  Result<void> declareCallable(const BodyContext& context, const Cursor& member,
                               bool action);
  Result<void> declareModel(const BodyContext& context, const Cursor& member);
  Result<void> declareId(const BodyContext& context, const Cursor& member);
  Result<void> createInstance(const BodyContext& context, const Cursor& member);
  Result<void> walkWhen(const BodyContext& context, const Cursor& member);
  Result<std::uint32_t> newElement(ElementInfo element);
  void addPending(PendingKind kind, std::uint32_t element,
                  std::uint32_t property, std::uint32_t local,
                  const Cursor& member);
  void misplaced(const Cursor& member);
  bool declaredNameTaken(std::uint32_t component, std::string_view name);
  void addName(std::uint32_t component, NameKind kind, std::string_view name,
               std::uint32_t index);
  Type resolveType(const Cursor& name);
  ElementType resolveElementType(const Cursor& name);

  Result<void> assignSlots();
  std::uint32_t slotCountOf(const ElementInfo& element) const;
  Result<void> typePending();
  Result<void> typeCondition(std::size_t index);
  Result<void> typeAssignment(std::size_t index);
  Result<void> typeInitializer(std::size_t index);
  Result<void> typeTwoWay(std::size_t index);
  Result<void> typeAnimation(std::size_t index);
  Result<void> typeHandler(const Pending& pending, const Cursor& name,
                           const std::optional<Cursor>& expression,
                           Scope scope);
  Result<void> recordBinding(BindingKind kind, std::uint32_t element,
                             std::uint32_t target, const Cursor& member,
                             const std::optional<Cursor>& expression,
                             const Pending& pending);

  Scope scopeOf(std::uint32_t element) const;
  bool isOpaque(std::uint32_t element) const;
  std::optional<PropertyRef> findProperty(std::uint32_t element,
                                          std::string_view name) const;
  Resolved resolveHead(const Scope& scope, const Cursor& token);
  Resolved resolveMember(const Resolved& current, const Cursor& token);
  Resolved resolvePath(const Scope& scope, ChildStream& children);
  bool readable(const Resolved& resolved, Span span);
  bool writable(std::uint32_t element, const PropertyRef& property, Span span);

  Type typeOf(const Scope& scope, const Cursor& expression);
  Type typeOfLiteral(const Cursor& literal);
  Type typeOfPathNode(const Scope& scope, const Cursor& node);
  Type typeOfCall(const Scope& scope, const Cursor& call);
  Type typeOfUnary(const Scope& scope, const Cursor& node);
  Type typeOfBinary(const Scope& scope, const Cursor& node);
  Type typeOfConditional(const Scope& scope, const Cursor& node);
  Type binaryResult(syntax::TokenKind op, Type left, Type right, Span span);
  Type additiveResult(Type left, Type right, Span span);

  void report(const ErrorDefinition& code, Span span, std::string detail = {});
  void ensureSource();
  std::string_view nameText(Span span);
  std::string_view propertyName(std::uint32_t element, std::uint32_t local);
  std::string elementLabel(std::uint32_t element);
  std::string slotLabel(std::uint32_t slot);
  std::uint32_t slotOf(std::uint32_t element, std::uint32_t local) const;
  std::uint32_t elementOfSlot(std::uint32_t slot) const;

  void finishGraph();
  void unionSlots(std::uint32_t left, std::uint32_t right);
  std::uint32_t findSlot(std::uint32_t slot);
  void reportDuplicates();
  void reportUnsetGeometry();
  void findCycles();
  void reportCycle(std::uint32_t binding, std::span<const std::uint32_t> cycle);
  CheckOutput finish();

  syntax::SyntaxNode treeRoot_;
  const syntax::GreenNode* root_ = nullptr;
  SemanticModel model_;
  std::vector<CheckDiagnostic> diagnostics_;
  std::unordered_map<std::string_view, FileName> fileNames_;
  std::unordered_map<NameKey, std::uint32_t, NameKeyHash> names_;
  std::vector<Declaration> declarations_;
  std::vector<Pending> pending_;
  std::vector<std::uint32_t> conditionStack_;
  std::vector<std::uint32_t> chainItems_;
  std::vector<Dependency> conditionReads_;
  std::vector<Dependency> reads_;
  std::vector<BindEvent> bindEvents_;
  std::vector<std::string_view> parameterNames_;
  std::unordered_set<std::uint64_t> handlerKeys_;
  std::string source_;
  bool sourceReady_ = false;
};
}
