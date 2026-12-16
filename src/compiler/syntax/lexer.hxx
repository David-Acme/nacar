#pragma once

#include "compiler/syntax/token-kind.hxx"

#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::syntax
{
inline constexpr std::uint32_t MAX_SOURCE_BYTES = 4U * 1024U * 1024U;
inline constexpr std::uint32_t MAX_TOKEN_BYTES = 64U * 1024U;

struct Lexeme
{
  TokenKind kind = TokenKind::eof;
  std::uint32_t begin = 0;
  std::uint32_t length = 0;
  std::uint32_t unitLength = 0;
};

struct Diagnostic
{
  const ErrorDefinition* code = nullptr;
  std::uint32_t begin = 0;
  std::uint32_t length = 0;
};

struct LexOutput
{
  std::vector<Lexeme> lexemes;
  std::vector<Diagnostic> diagnostics;
};

Result<LexOutput> lex(std::string_view source);
}
