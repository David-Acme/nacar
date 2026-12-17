#include "cli/source-diagnostics.hxx"

#include "cli/diagnostic.hxx"
#include "compiler/check/check.hxx"
#include "compiler/syntax/line-index.hxx"
#include "compiler/syntax/parser.hxx"

#include <algorithm>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::cli
{
namespace
{
struct Located
{
  std::uint32_t begin = 0;
  Diagnostic diagnostic;
};

Result<Diagnostic> locate(const syntax::LineIndex& index, std::string_view file,
                          std::uint32_t begin, std::uint32_t length,
                          const ErrorDefinition* definition, std::string detail)
{
  const auto start = index.lineColumnOf(begin);
  if (!start) {
    return tl::unexpected(start.error());
  }
  const auto end = index.lineColumnOf(begin + length);
  if (!end) {
    return tl::unexpected(end.error());
  }
  return Diagnostic{.file = std::string{file},
                    .path = {},
                    .line = start->line,
                    .column = start->column,
                    .endLine = end->line,
                    .endColumn = end->column,
                    .definition = definition,
                    .detail = std::move(detail)};
}
}

Error withSource(Error error, std::string_view file)
{
  error.detail = error.detail.empty() ? std::string{file}
                                      : std::string{file} + ": " + error.detail;
  return error;
}

Result<SourceAnalysis> analyzeSource(std::string_view file,
                                     std::string_view source)
{
  auto parsed = syntax::parse(source);
  if (!parsed) {
    return tl::unexpected(withSource(parsed.error(), file));
  }
  auto checked = check::check(*parsed);
  if (!checked) {
    return tl::unexpected(withSource(checked.error(), file));
  }
  return SourceAnalysis{.parsed = std::move(*parsed),
                        .checked = std::move(*checked)};
}

Result<std::vector<Diagnostic>>
sourceDiagnostics(std::string_view file, std::string_view source,
                  const SourceAnalysis& analysis)
{
  const auto index = syntax::LineIndex{source};
  auto located = std::vector<Located>{};
  located.reserve(analysis.parsed.diagnostics.size() +
                  analysis.checked.diagnostics.size());
  for (const auto& parseDiagnostic : analysis.parsed.diagnostics) {
    auto item = locate(index, file, parseDiagnostic.begin,
                       parseDiagnostic.length, parseDiagnostic.code, {});
    if (!item) {
      return tl::unexpected(item.error());
    }
    located.push_back(Located{.begin = parseDiagnostic.begin,
                              .diagnostic = std::move(*item)});
  }
  for (const auto& checkDiagnostic : analysis.checked.diagnostics) {
    auto item =
        locate(index, file, checkDiagnostic.begin, checkDiagnostic.length,
               checkDiagnostic.code, checkDiagnostic.detail);
    if (!item) {
      return tl::unexpected(item.error());
    }
    located.push_back(Located{.begin = checkDiagnostic.begin,
                              .diagnostic = std::move(*item)});
  }
  std::ranges::stable_sort(located, [](const Located& left,
                                       const Located& right) {
    if (left.begin != right.begin) {
      return left.begin < right.begin;
    }
    return left.diagnostic.definition->code < right.diagnostic.definition->code;
  });
  auto diagnostics = std::vector<Diagnostic>{};
  diagnostics.reserve(located.size());
  for (auto& item : located) {
    diagnostics.push_back(std::move(item.diagnostic));
  }
  return diagnostics;
}
}
