#pragma once

#include <cstddef>
#include <cstdint>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::gates
{
struct Comment
{
  std::size_t line = 0;
  std::size_t endLine = 0;

  friend bool operator==(const Comment&, const Comment&) = default;
};

struct ScannedSource
{
  std::string code;
  std::vector<Comment> comments;
};

enum class TokenKind : std::uint8_t
{
  identifier,
  number,
  literal,
  punctuator,
  endOfLine
};

struct Token
{
  TokenKind kind = TokenKind::punctuator;
  std::string text;
  std::size_t line = 0;

  friend bool operator==(const Token&, const Token&) = default;
};

Result<ScannedSource> scanSource(std::string_view text);
std::vector<Token> tokenize(std::string_view code);
std::size_t errorLine(const Error& error);
}
