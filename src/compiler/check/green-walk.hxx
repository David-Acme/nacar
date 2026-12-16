#pragma once

#include "compiler/check/check.hxx"
#include "compiler/syntax/green.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace nacar::check
{
struct Cursor
{
  syntax::GreenElement element;
  std::uint32_t offset = 0;
};

bool isNode(const Cursor& cursor);
bool isToken(const Cursor& cursor);
const syntax::GreenNode& nodeOf(const Cursor& cursor);
const syntax::GreenToken& tokenOf(const Cursor& cursor);
syntax::NodeKind nodeKindOf(const Cursor& cursor);
syntax::TokenKind tokenKindOf(const Cursor& cursor);
std::string_view tokenTextOf(const Cursor& cursor);
Span spanOf(const Cursor& cursor);
bool isExpressionKind(syntax::NodeKind kind);
bool isMemberKind(syntax::NodeKind kind);

class ChildStream
{
public:
  explicit ChildStream(const Cursor& node);

  bool done() const;
  Cursor peek() const;
  Cursor next();

private:
  const std::vector<syntax::GreenElement>* children_ = nullptr;
  std::size_t index_ = 0;
  std::uint32_t offset_ = 0;
};
}
