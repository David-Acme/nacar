#include "compiler/check/check.hxx"
#include "compiler/check/element-catalog.hxx"
#include "compiler/syntax/parser.hxx"
#include "property.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <map>
#include <nacar/test/seeded-random.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::check::SemanticModel;
using nacar::test::SeededRandom;
using nacar::test_support::checkProperty;
using nacar::test_support::PropertySpec;

inline constexpr std::uint64_t DEPENDENCY_SEED = 0x5eed0c0ffeeULL;
inline constexpr std::size_t MAX_ROOT_PROPERTIES = 8;
inline constexpr std::size_t MAX_CHILDREN = 6;
inline constexpr std::size_t MAX_TERMS = 4;
inline constexpr std::string_view CYCLE_CODE = "check.binding-cycle";

std::string expression(SeededRandom& random, std::size_t properties,
                       std::size_t children)
{
  auto text = std::string{};
  const auto terms = random.below(MAX_TERMS) + 1;
  for (auto term = std::size_t{0}; term < terms; ++term) {
    if (term > 0) {
      text += " + ";
    }
    switch (random.below(3)) {
      case 0:
        text += "p" + std::to_string(random.below(properties));
        break;
      case 1:
        text += "e" + std::to_string(random.below(children)) + ".width";
        break;
      default:
        text += "e" + std::to_string(random.below(children)) + ".height";
        break;
    }
  }
  return text;
}

std::string generateComponent(SeededRandom& random)
{
  const auto properties = random.below(MAX_ROOT_PROPERTIES) + 1;
  const auto children = random.below(MAX_CHILDREN) + 1;
  auto text = std::string{"export component Gen {\n"};
  for (auto index = std::size_t{0}; index < properties; ++index) {
    text += "    in property p" + std::to_string(index) + ": length\n";
  }
  for (auto index = std::size_t{0}; index < children; ++index) {
    const auto id = "e" + std::to_string(index);
    text += "    Rect {\n        id: " + id +
            "\n        width: " + expression(random, properties, children) +
            "\n        height: " + expression(random, properties, children) +
            "\n    }\n";
  }
  return text + "}\n";
}

std::string labelOf(std::uint32_t element)
{
  return element == 0 ? "root" : "e" + std::to_string(element - 1U);
}

std::string nameOf(std::uint32_t element, std::uint32_t local)
{
  if (element == 0 && local >= nacar::check::ITEM_PROPERTY_COUNT) {
    return "p" + std::to_string(local - nacar::check::ITEM_PROPERTY_COUNT);
  }
  const auto catalog = element == 0 ? nacar::check::ITEM_ELEMENT : 1U;
  return std::string{
      nacar::check::catalogElements()[catalog].properties[local].name};
}

std::string keyOf(std::uint32_t element, std::uint32_t local)
{
  return labelOf(element) + "." + nameOf(element, local);
}

std::vector<std::string> naiveDependencies(std::string_view expression)
{
  auto keys = std::vector<std::string>{};
  auto rest = expression;
  while (!rest.empty()) {
    const auto split = rest.find(" + ");
    const auto term = rest.substr(0, split);
    keys.emplace_back(term.front() == 'p' ? "root." + std::string{term}
                                          : std::string{term});
    if (split == std::string_view::npos) {
      break;
    }
    rest.remove_prefix(split + 3);
  }
  std::sort(keys.begin(), keys.end());
  keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
  return keys;
}

bool hasCycle(const std::map<std::string, std::vector<std::string>>& edges)
{
  auto nodes = std::map<std::string, std::size_t>{};
  auto reverse = std::map<std::string, std::vector<std::string>>{};
  for (const auto& [target, dependencies] : edges) {
    nodes[target] = dependencies.size();
    for (const auto& dependency : dependencies) {
      nodes.try_emplace(dependency, 0);
      reverse[dependency].push_back(target);
    }
  }
  auto ready = std::vector<std::string>{};
  for (const auto& [name, outgoing] : nodes) {
    if (outgoing == 0) {
      ready.push_back(name);
    }
  }
  auto removed = std::size_t{0};
  while (!ready.empty()) {
    const auto name = ready.back();
    ready.pop_back();
    ++removed;
    for (const auto& dependent : reverse[name]) {
      if (--nodes[dependent] == 0) {
        ready.push_back(dependent);
      }
    }
  }
  return removed < nodes.size();
}

std::optional<std::string> checkDependencies(const std::string& source)
{
  const auto parsed = nacar::syntax::parse(source);
  if (!parsed.has_value()) {
    return "the generated source does not parse";
  }
  const auto checked = nacar::check::check(*parsed);
  if (!checked.has_value()) {
    return "check failed with " + std::string{checked.error().definition->code};
  }
  const auto& model = checked->model;
  auto cycles = false;
  for (const auto& diagnostic : checked->diagnostics) {
    if (diagnostic.code->code != CYCLE_CODE) {
      return "unexpected diagnostic " + std::string{diagnostic.code->code};
    }
    cycles = true;
  }
  if (model.bindings.size() != 2 * (model.elements.size() - 1)) {
    return "bindings are not width then height for every child";
  }
  auto edges = std::map<std::string, std::vector<std::string>>{};
  for (auto binding = std::uint32_t{0}; binding < model.bindings.size();
       ++binding) {
    const auto& info = model.bindings[binding];
    const auto target = keyOf(info.element, info.target);
    const auto expression =
        std::string{std::string_view{source}.substr(info.expression.begin,
                                                    info.expression.length)};
    const auto expected = naiveDependencies(expression);
    auto actual = std::vector<std::string>{};
    auto previous = std::pair<std::uint32_t, std::uint32_t>{0, 0};
    for (const auto& dependency : model.dependenciesOf(binding)) {
      const auto current = std::pair{dependency.element, dependency.property};
      if (!actual.empty() && !(previous < current)) {
        return "dependency set of binding " + std::to_string(binding) +
               " is not sorted and unique";
      }
      previous = current;
      actual.push_back(keyOf(dependency.element, dependency.property));
    }
    std::sort(actual.begin(), actual.end());
    if (actual != expected) {
      return "dependency set of binding " + std::to_string(binding) +
             " differs from the source text " + expression;
    }
    edges[target] = expected;
  }
  if (hasCycle(edges) != cycles) {
    return "cycle diagnostics disagree with the naive graph";
  }
  return std::nullopt;
}
}

TEST_CASE("random components give the dependency sets of their source text",
          "[compiler-check][property]")
{
  checkProperty(PropertySpec{.name = "compiler-check dependency sets",
                             .seed = DEPENDENCY_SEED,
                             .generate = generateComponent,
                             .check = checkDependencies});
}
