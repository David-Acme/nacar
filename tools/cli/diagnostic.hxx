#pragma once

#include <cstddef>
#include <cstdio>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace nacar::cli
{
struct Diagnostic
{
  std::string file;
  std::string path;
  std::size_t line = 0;
  std::size_t column = 0;
  std::size_t endLine = 0;
  std::size_t endColumn = 0;
  const ErrorDefinition* definition = nullptr;
  std::string detail;
};

void printDiagnostics(std::FILE* out,
                      const std::vector<Diagnostic>& diagnostics);
Result<std::string> diagnosticsJson(const std::vector<Diagnostic>& diagnostics);
}
