#pragma once

#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/line-index.hxx"
#include "compiler/syntax/syntax-tree.hxx"

#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::syntax
{
inline constexpr std::uint32_t MAX_NESTING_DEPTH = 96;
inline constexpr std::uint32_t MAX_PARSE_DIAGNOSTICS = 100;

struct ParseDiagnostic
{
  const ErrorDefinition* code = nullptr;
  std::uint32_t begin = 0;
  std::uint32_t length = 0;
  LineColumn position;
};

struct ParseOutput
{
  SyntaxTree tree;
  std::vector<ParseDiagnostic> diagnostics;
};

Result<ParseOutput> parse(std::string_view source);
}
