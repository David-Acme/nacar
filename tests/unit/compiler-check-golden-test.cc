#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"
#include "compilerCheckGoldenFiles.hxx"
#include "embedded-file.hxx"
#include "runtime/catalog/element-catalog.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::check::CheckOutput;
using nacar::check::SemanticModel;
using nacar::check::Type;
using nacar::check::TypeKind;

std::string textOf(std::span<const std::uint8_t> bytes)
{
  auto text = std::string(bytes.size(), '\0');
  std::memcpy(text.data(), bytes.data(), bytes.size());
  return text;
}

std::string spanText(std::string_view source, nacar::check::Span span)
{
  return std::string{source.substr(span.begin, span.length)};
}

std::string typeText(Type type)
{
  switch (type.kind) {
    case TypeKind::unknown:
      return "?";
    case TypeKind::boolean:
      return "bool";
    case TypeKind::string:
      return "string";
    case TypeKind::length:
      return "length";
    case TypeKind::duration:
      return "duration";
    case TypeKind::instant:
      return "instant";
    case TypeKind::date:
      return "date";
    case TypeKind::money:
      return "money";
    case TypeKind::color:
      return "color";
    case TypeKind::zero:
      return "zero";
    case TypeKind::component:
      return "c" + std::to_string(type.index);
    case TypeKind::opaque:
      return "import" + std::to_string(type.index);
  }
  return "?";
}

std::string propertyName(std::string_view source, const SemanticModel& model,
                         std::uint32_t element, std::uint32_t local)
{
  const auto& info = model.elements[element];
  if (info.type.kind == nacar::check::ElementKind::catalog) {
    return std::string{nacar::catalog::catalogElements()[info.type.index]
                           .properties[local]
                           .name};
  }
  const auto& component = model.components[info.type.index];
  const auto isState = component.kind == nacar::check::ComponentKind::state;
  const auto base = isState ? 0U : nacar::catalog::ITEM_PROPERTY_COUNT;
  if (local < base) {
    return std::string{
        nacar::catalog::catalogElements()[nacar::catalog::ITEM_ELEMENT]
            .properties[local]
            .name};
  }
  return spanText(source,
                  model.properties[component.firstProperty + local - base]
                      .name);
}

std::string elementText(std::uint32_t element)
{
  return "e" + std::to_string(element);
}

std::string dependencyText(std::string_view source, const SemanticModel& model,
                           const nacar::check::Dependency& dependency)
{
  if (dependency.property == nacar::check::OPAQUE_PROPERTY) {
    return elementText(dependency.element) + ".?";
  }
  return elementText(dependency.element) + "." +
         propertyName(source, model, dependency.element, dependency.property);
}

std::string_view qualifierText(nacar::check::Qualifier qualifier)
{
  switch (qualifier) {
    case nacar::check::Qualifier::none:
      return "none";
    case nacar::check::Qualifier::in:
      return "in";
    case nacar::check::Qualifier::out:
      return "out";
    case nacar::check::Qualifier::inout:
      return "inout";
    case nacar::check::Qualifier::privateProperty:
      return "private";
  }
  return "none";
}

std::string spanPair(nacar::check::Span span)
{
  return "[" + std::to_string(span.begin) + "," +
         std::to_string(span.begin + span.length) + ")";
}

std::string dumpModel(std::string_view source, const CheckOutput& output)
{
  const auto& model = output.model;
  auto text = std::string{};
  text += "diagnostics " + std::to_string(output.diagnostics.size()) + "\n";
  for (const auto& diagnostic : output.diagnostics) {
    text += std::string{diagnostic.code->code} + " " +
            std::to_string(diagnostic.position.line) + ":" +
            std::to_string(diagnostic.position.column) + " " +
            spanPair({.begin = diagnostic.begin, .length = diagnostic.length});
    if (!diagnostic.detail.empty()) {
      text += " " + diagnostic.detail;
    }
    text += '\n';
  }
  text += "components " + std::to_string(model.components.size()) + "\n";
  for (auto index = std::size_t{0}; index < model.components.size(); ++index) {
    const auto& component = model.components[index];
    text +=
        "c" + std::to_string(index) + " " + spanText(source, component.name) +
        (component.exported ? " exported" : " private") +
        (component.kind == nacar::check::ComponentKind::state ? " state" : "") +
        " root=e" + std::to_string(component.root) +
        " properties=" + std::to_string(component.firstProperty) + "+" +
        std::to_string(component.propertyCount) +
        " callables=" + std::to_string(component.firstCallable) + "+" +
        std::to_string(component.callableCount) + "\n";
  }
  text += "imports " + std::to_string(model.imports.size()) + "\n";
  for (const auto& import : model.imports) {
    text += spanText(source, import) + "\n";
  }
  for (auto index = std::size_t{0}; index < model.properties.size(); ++index) {
    const auto& property = model.properties[index];
    text += "p" + std::to_string(index) + " c" +
            std::to_string(property.component) + " " +
            spanText(source, property.name) + " " +
            std::string{qualifierText(property.qualifier)} + " " +
            typeText(property.type) + "\n";
  }
  for (auto index = std::size_t{0}; index < model.callables.size(); ++index) {
    const auto& callable = model.callables[index];
    text += "f" + std::to_string(index) + " c" +
            std::to_string(callable.component) + " " +
            spanText(source, callable.name) +
            (callable.action ? " action" : " callback") + " (";
    for (auto parameter = std::uint32_t{0}; parameter < callable.parameterCount;
         ++parameter) {
      const auto& info = model.parameters[callable.firstParameter + parameter];
      text += (parameter == 0 ? "" : ", ") + spanText(source, info.name) + ":" +
              typeText(info.type);
    }
    text += ")\n";
  }
  text += "elements " + std::to_string(model.elements.size()) + "\n";
  for (auto index = std::size_t{0}; index < model.elements.size(); ++index) {
    const auto& element = model.elements[index];
    text += elementText(static_cast<std::uint32_t>(index)) + " " +
            spanText(source, element.typeName);
    switch (element.type.kind) {
      case nacar::check::ElementKind::catalog:
        text += " catalog";
        break;
      case nacar::check::ElementKind::component:
        text += " component c" + std::to_string(element.type.index);
        break;
      case nacar::check::ElementKind::opaque:
        text += " opaque";
        break;
      case nacar::check::ElementKind::unknown:
        text += " unknown";
        break;
    }
    text += " c" + std::to_string(element.component);
    text += element.root ? " root" : "";
    text += element.id.length != 0 ? " id=" + spanText(source, element.id) : "";
    text += element.parent != nacar::check::NO_INDEX
                ? " parent=e" + std::to_string(element.parent)
                : "";
    text += " slots=" + std::to_string(element.firstSlot) + "+" +
            std::to_string(element.slotCount) + "\n";
  }
  text += "bindings " + std::to_string(model.bindings.size()) + "\n";
  for (auto index = std::size_t{0}; index < model.bindings.size(); ++index) {
    const auto& binding = model.bindings[index];
    text += "b" + std::to_string(index) + " ";
    switch (binding.kind) {
      case nacar::check::BindingKind::assignment:
        text += "assign";
        break;
      case nacar::check::BindingKind::initializer:
        text += "init";
        break;
      case nacar::check::BindingKind::handler:
        text += "handler";
        break;
    }
    text += " " + elementText(binding.element) + ".";
    if (binding.kind == nacar::check::BindingKind::handler) {
      text += "signal" + std::to_string(binding.target);
    }
    else if (binding.target == nacar::check::OPAQUE_PROPERTY) {
      text += '?';
    }
    else {
      text += propertyName(source, model, binding.element, binding.target);
    }
    text += " " + spanPair(binding.expression) + " deps=";
    auto first = true;
    for (const auto& dependency :
         model.dependenciesOf(static_cast<std::uint32_t>(index))) {
      text += (first ? "" : ",") + dependencyText(source, model, dependency);
      first = false;
    }
    text += '\n';
  }
  text += "aliases " + std::to_string(model.aliases.size()) + "\n";
  for (const auto& alias : model.aliases) {
    text += elementText(alias.element) + " <=> ";
    text += alias.pathElement == nacar::check::NO_INDEX
                ? "?"
                : elementText(alias.pathElement) + "." +
                      (alias.pathProperty == nacar::check::OPAQUE_PROPERTY
                           ? std::string{"?"}
                           : propertyName(source, model, alias.pathElement,
                                          alias.pathProperty));
    text += '\n';
  }
  text += "storage\n";
  for (auto slot = std::size_t{0}; slot < model.storage.size(); ++slot) {
    if (model.storage[slot] != slot) {
      text += "s" + std::to_string(slot) + " -> s" +
              std::to_string(model.storage[slot]) + "\n";
    }
  }
  return text;
}

std::string_view stemOf(std::string_view name)
{
  return name.substr(0, name.rfind('.'));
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
    if (extensionOf(file.name) == ".expected" && stemOf(file.name) == stem) {
      return &file;
    }
  }
  return nullptr;
}

void writeActual(std::string_view stem, const std::string& actual)
{
  const auto* directory = std::getenv("NACAR_CHECK_GOLDEN_OUT");
  if (directory == nullptr) {
    return;
  }
  auto stream = std::ofstream{std::string{directory} + "/" + std::string{stem} +
                              ".expected"};
  stream << actual;
}
}

TEST_CASE("golden .nac inputs produce the expected diagnostics and model",
          "[compiler-check][golden]")
{
  const auto files = nacar::test::compilerCheckGoldenFiles();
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
    const auto actual = dumpModel(source, *checked);
    writeActual(stem, actual);
    const auto* expected = findExpected(files, stem);
    CHECK(expected != nullptr);
    if (expected != nullptr) {
      CHECK(textOf(expected->bytes) == actual);
    }
  }
  CHECK(sources >= 25);
}
