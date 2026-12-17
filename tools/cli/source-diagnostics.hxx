#pragma once

#include "cli/diagnostic.hxx"
#include "compiler/check/check.hxx"
#include "compiler/syntax/parser.hxx"

#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::cli
{
struct SourceAnalysis
{
  syntax::ParseOutput parsed;
  check::CheckOutput checked;
};

Error withSource(Error error, std::string_view file);
Result<SourceAnalysis> analyzeSource(std::string_view file,
                                     std::string_view source);
Result<std::vector<Diagnostic>>
sourceDiagnostics(std::string_view file, std::string_view source,
                  const SourceAnalysis& analysis);
}
