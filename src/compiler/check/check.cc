#include "compiler/check/check.hxx"

#include "compiler/check/check-errors.hxx"
#include "compiler/check/checker.hxx"
#include "compiler/check/element-catalog.hxx"
#include "compiler/check/green-walk.hxx"
#include "compiler/syntax/green.hxx"
#include "compiler/syntax/line-index.hxx"
#include "compiler/syntax/parser.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacar::check
{
std::size_t NameKeyHash::operator()(const NameKey& key) const noexcept
{
  const auto text = std::hash<std::string_view>{}(key.name);
  return text ^ (static_cast<std::size_t>(key.scope) * 1000003U +
                 static_cast<std::size_t>(key.kind));
}

std::span<const Dependency>
SemanticModel::dependenciesOf(std::uint32_t binding) const
{
  const auto& info = bindings[binding];
  return std::span<const Dependency>{dependencyList}
      .subspan(info.firstDependency, info.dependencyCount);
}

std::uint32_t SemanticModel::storageOf(std::uint32_t element,
                                       std::uint32_t property) const
{
  if (element >= elements.size() || property == OPAQUE_PROPERTY ||
      property >= elements[element].slotCount) {
    return NO_INDEX;
  }
  return storage[elements[element].firstSlot + property];
}

Checker::Checker(const syntax::ParseOutput& parsed)
    : treeRoot_{parsed.tree.root()}, root_{treeRoot_.green()}
{
}

Result<CheckOutput> Checker::run()
{
  if (auto declared = declareFile(); !declared) {
    return tl::unexpected(declared.error());
  }
  for (const auto& declaration : declarations_) {
    if (auto walked = walkComponent(declaration); !walked) {
      return tl::unexpected(walked.error());
    }
  }
  if (auto slotted = assignSlots(); !slotted) {
    return tl::unexpected(slotted.error());
  }
  if (auto typed = typePending(); !typed) {
    return tl::unexpected(typed.error());
  }
  finishGraph();
  return finish();
}

Result<void> Checker::declareFile()
{
  auto children = ChildStream{Cursor{.element = root_, .offset = 0}};
  while (!children.done()) {
    const auto child = children.next();
    if (isToken(child)) {
      continue;
    }
    auto declared = Result<void>{};
    switch (nodeKindOf(child)) {
      case syntax::NodeKind::importDecl:
        declared = declareImport(child);
        break;
      case syntax::NodeKind::componentDecl:
      case syntax::NodeKind::stateDecl:
        declared = declareComponent(child);
        break;
      default:
        break;
    }
    if (!declared) {
      return declared;
    }
  }
  return {};
}

Result<void> Checker::declareImport(const Cursor& node)
{
  auto children = ChildStream{node};
  auto afterBrace = false;
  while (!children.done()) {
    const auto child = children.next();
    if (!isToken(child)) {
      continue;
    }
    if (tokenKindOf(child) == syntax::TokenKind::leftBrace) {
      afterBrace = true;
      continue;
    }
    if (!afterBrace || tokenKindOf(child) != syntax::TokenKind::identifier) {
      continue;
    }
    const auto span = spanOf(child);
    const auto text = tokenTextOf(child);
    if (fileNames_.contains(text)) {
      report(check_errors::DUPLICATE_DECLARATION, span);
      continue;
    }
    fileNames_.emplace(text, FileName{.kind = FileNameKind::importName,
                                      .index = static_cast<std::uint32_t>(
                                          model_.imports.size())});
    model_.imports.push_back(span);
  }
  return {};
}

Result<void> Checker::declareComponent(const Cursor& node)
{
  auto name = std::optional<Cursor>{};
  auto exported = false;
  auto children = ChildStream{node};
  while (!children.done()) {
    const auto child = children.next();
    if (!isToken(child)) {
      continue;
    }
    if (tokenKindOf(child) == syntax::TokenKind::keywordExport) {
      exported = true;
    }
    if (!name && tokenKindOf(child) == syntax::TokenKind::identifier) {
      name = child;
    }
  }
  if (!name) {
    return {};
  }
  const auto text = tokenTextOf(*name);
  const auto span = spanOf(*name);
  if (fileNames_.contains(text)) {
    report(check_errors::DUPLICATE_DECLARATION, span);
    return {};
  }
  if (model_.components.size() >= MAX_CHECK_COMPONENTS) {
    return fail(check_errors::TOO_MANY_COMPONENTS,
                "more than " + std::to_string(MAX_CHECK_COMPONENTS) +
                    " components");
  }
  const auto isState = nodeKindOf(node) == syntax::NodeKind::stateDecl;
  const auto index = static_cast<std::uint32_t>(model_.components.size());
  model_.components.push_back(
      ComponentInfo{.name = span,
                    .span = spanOf(node),
                    .exported = exported,
                    .kind = isState ? ComponentKind::state
                                    : ComponentKind::component});
  fileNames_.emplace(text, FileName{.kind = isState ? FileNameKind::state
                                                    : FileNameKind::component,
                                    .index = index});
  declarations_.push_back(Declaration{.component = index, .node = node});
  return {};
}

CheckOutput Checker::finish()
{
  std::stable_sort(diagnostics_.begin(), diagnostics_.end(),
                   [](const CheckDiagnostic& left,
                      const CheckDiagnostic& right) {
                     return left.begin < right.begin;
                   });
  if (diagnostics_.size() > MAX_CHECK_DIAGNOSTICS) {
    diagnostics_.resize(MAX_CHECK_DIAGNOSTICS);
  }
  if (!diagnostics_.empty()) {
    ensureSource();
    const auto lines = syntax::LineIndex{source_};
    for (auto& diagnostic : diagnostics_) {
      diagnostic.position =
          lines.lineColumnOf(diagnostic.begin).value_or(syntax::LineColumn{});
    }
  }
  return CheckOutput{.model = std::move(model_),
                     .diagnostics = std::move(diagnostics_)};
}

void Checker::ensureSource()
{
  if (!sourceReady_) {
    source_ = treeRoot_.text();
    sourceReady_ = true;
  }
}

std::string_view Checker::nameText(Span span)
{
  ensureSource();
  return std::string_view{source_}.substr(span.begin, span.length);
}

void Checker::report(const ErrorDefinition& code, Span span, std::string detail)
{
  diagnostics_.push_back(CheckDiagnostic{.code = &code,
                                         .begin = span.begin,
                                         .length = span.length,
                                         .position = {},
                                         .detail = std::move(detail)});
}

Result<CheckOutput> check(const syntax::ParseOutput& parsed)
{
  auto checker = Checker{parsed};
  return checker.run();
}
}
