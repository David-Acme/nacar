#pragma once

#include "compiler/syntax/line-index.hxx"
#include "compiler/syntax/parser.hxx"

#include <cstdint>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <vector>

namespace nacar::check
{
inline constexpr std::uint32_t NO_INDEX =
    std::numeric_limits<std::uint32_t>::max();
inline constexpr std::uint32_t OPAQUE_PROPERTY = NO_INDEX - 1U;
inline constexpr std::uint32_t MAX_CHECK_COMPONENTS = 1024;
inline constexpr std::uint32_t MAX_CHECK_ELEMENTS = 16384;
inline constexpr std::uint32_t MAX_CHECK_SLOTS = 1U << 20U;
inline constexpr std::uint32_t MAX_CHECK_BINDINGS = 65536;
inline constexpr std::uint32_t MAX_CHECK_DEPENDENCIES = 1U << 20U;
inline constexpr std::uint32_t MAX_CHECK_DIAGNOSTICS = 100;

struct Span
{
  std::uint32_t begin = 0;
  std::uint32_t length = 0;

  friend bool operator==(const Span&, const Span&) = default;
};

enum class TypeKind : std::uint8_t
{
  unknown,
  boolean,
  string,
  length,
  duration,
  instant,
  date,
  money,
  color,
  zero,
  component,
  opaque
};

struct Type
{
  TypeKind kind = TypeKind::unknown;
  std::uint32_t index = NO_INDEX;

  friend bool operator==(const Type&, const Type&) = default;
};

enum class Qualifier : std::uint8_t
{
  none,
  in,
  out,
  inout,
  privateProperty
};

enum class ComponentKind : std::uint8_t
{
  component,
  state
};

enum class ElementKind : std::uint8_t
{
  catalog,
  component,
  opaque,
  unknown
};

enum class BindingKind : std::uint8_t
{
  assignment,
  initializer,
  handler
};

struct ElementType
{
  ElementKind kind = ElementKind::unknown;
  std::uint32_t index = NO_INDEX;
};

struct ComponentInfo
{
  Span name{};
  Span span{};
  bool exported = false;
  ComponentKind kind = ComponentKind::component;
  std::uint32_t root = NO_INDEX;
  std::uint32_t firstProperty = 0;
  std::uint32_t propertyCount = 0;
  std::uint32_t firstCallable = 0;
  std::uint32_t callableCount = 0;
};

struct PropertyInfo
{
  Span name{};
  Span span{};
  std::uint32_t component = NO_INDEX;
  Qualifier qualifier = Qualifier::none;
  Type type{};
};

struct CallableInfo
{
  Span name{};
  Span span{};
  std::uint32_t component = NO_INDEX;
  bool action = false;
  std::uint32_t firstParameter = 0;
  std::uint32_t parameterCount = 0;
};

struct ParameterInfo
{
  Span name{};
  Span span{};
  Type type{};
};

struct ModelInfo
{
  Span name{};
  Span span{};
  std::uint32_t component = NO_INDEX;
};

struct ElementInfo
{
  Span span{};
  Span typeName{};
  Span id{};
  ElementType type{};
  std::uint32_t component = NO_INDEX;
  std::uint32_t parent = NO_INDEX;
  std::uint32_t firstSlot = 0;
  std::uint32_t slotCount = 0;
  bool root = false;
};

struct BindingInfo
{
  BindingKind kind = BindingKind::assignment;
  Span span{};
  Span expression{};
  std::uint32_t element = NO_INDEX;
  std::uint32_t target = NO_INDEX;
  std::uint32_t firstDependency = 0;
  std::uint32_t dependencyCount = 0;
};

struct Dependency
{
  std::uint32_t element = NO_INDEX;
  std::uint32_t property = NO_INDEX;

  friend bool operator==(const Dependency&, const Dependency&) = default;
};

struct AliasInfo
{
  Span span{};
  std::uint32_t element = NO_INDEX;
  std::uint32_t property = NO_INDEX;
  std::uint32_t pathElement = NO_INDEX;
  std::uint32_t pathProperty = NO_INDEX;
};

struct SemanticModel
{
  std::vector<Span> imports;
  std::vector<ComponentInfo> components;
  std::vector<PropertyInfo> properties;
  std::vector<CallableInfo> callables;
  std::vector<ParameterInfo> parameters;
  std::vector<ModelInfo> models;
  std::vector<ElementInfo> elements;
  std::vector<BindingInfo> bindings;
  std::vector<Dependency> dependencyList;
  std::vector<AliasInfo> aliases;
  std::vector<std::uint32_t> storage;

  std::span<const Dependency> dependenciesOf(std::uint32_t binding) const;
  std::uint32_t storageOf(std::uint32_t element, std::uint32_t property) const;
};

struct CheckDiagnostic
{
  const ErrorDefinition* code = nullptr;
  std::uint32_t begin = 0;
  std::uint32_t length = 0;
  syntax::LineColumn position;
  std::string detail;
};

struct CheckOutput
{
  SemanticModel model;
  std::vector<CheckDiagnostic> diagnostics;
};

Result<CheckOutput> check(const syntax::ParseOutput& parsed);
}
