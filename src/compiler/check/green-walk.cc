#include "compiler/check/green-walk.hxx"

#include "compiler/check/check.hxx"
#include "compiler/syntax/green.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <variant>
#include <vector>

namespace nacar::check
{
namespace
{
std::uint32_t lengthOf(const syntax::GreenElement& element)
{
  if (const auto* node = std::get_if<const syntax::GreenNode*>(&element)) {
    return (*node)->textLength();
  }
  return std::get<const syntax::GreenToken*>(element)->fullLength();
}

std::optional<std::uint32_t> firstTokenBegin(const Cursor& cursor)
{
  if (isToken(cursor)) {
    return cursor.offset + tokenOf(cursor).triviaLength();
  }
  auto children = ChildStream{cursor};
  while (!children.done()) {
    if (const auto begin = firstTokenBegin(children.next())) {
      return begin;
    }
  }
  return std::nullopt;
}
}

bool isNode(const Cursor& cursor)
{
  return std::holds_alternative<const syntax::GreenNode*>(cursor.element);
}

bool isToken(const Cursor& cursor)
{
  return std::holds_alternative<const syntax::GreenToken*>(cursor.element);
}

const syntax::GreenNode& nodeOf(const Cursor& cursor)
{
  return *std::get<const syntax::GreenNode*>(cursor.element);
}

const syntax::GreenToken& tokenOf(const Cursor& cursor)
{
  return *std::get<const syntax::GreenToken*>(cursor.element);
}

syntax::NodeKind nodeKindOf(const Cursor& cursor)
{
  return nodeOf(cursor).kind();
}

syntax::TokenKind tokenKindOf(const Cursor& cursor)
{
  return tokenOf(cursor).kind();
}

std::string_view tokenTextOf(const Cursor& cursor)
{
  return tokenOf(cursor).text();
}

Span spanOf(const Cursor& cursor)
{
  if (isToken(cursor)) {
    const auto& token = tokenOf(cursor);
    return Span{.begin = cursor.offset + token.triviaLength(),
                .length = static_cast<std::uint32_t>(token.text().size())};
  }
  const auto begin = firstTokenBegin(cursor).value_or(cursor.offset);
  const auto end = cursor.offset + nodeOf(cursor).textLength();
  return Span{.begin = begin, .length = end > begin ? end - begin : 0};
}

bool isExpressionKind(syntax::NodeKind kind)
{
  switch (kind) {
    case syntax::NodeKind::literal:
    case syntax::NodeKind::nameExpr:
    case syntax::NodeKind::memberExpr:
    case syntax::NodeKind::callExpr:
    case syntax::NodeKind::unaryExpr:
    case syntax::NodeKind::binaryExpr:
    case syntax::NodeKind::parenExpr:
    case syntax::NodeKind::conditionalExpr:
      return true;
    default:
      return false;
  }
}

bool isMemberKind(syntax::NodeKind kind)
{
  switch (kind) {
    case syntax::NodeKind::propertyDecl:
    case syntax::NodeKind::callbackDecl:
    case syntax::NodeKind::actionDecl:
    case syntax::NodeKind::modelDecl:
    case syntax::NodeKind::animateMember:
    case syntax::NodeKind::whenBlock:
    case syntax::NodeKind::forBlock:
    case syntax::NodeKind::idAssignment:
    case syntax::NodeKind::propertyAssignment:
    case syntax::NodeKind::twoWayBinding:
    case syntax::NodeKind::componentInstance:
      return true;
    default:
      return false;
  }
}

ChildStream::ChildStream(const Cursor& node)
    : children_{&nodeOf(node).children()}, offset_{node.offset}
{
}

bool ChildStream::done() const
{
  return index_ >= children_->size();
}

Cursor ChildStream::peek() const
{
  return Cursor{.element = (*children_)[index_], .offset = offset_};
}

Cursor ChildStream::next()
{
  const auto current = peek();
  offset_ += lengthOf(current.element);
  ++index_;
  return current;
}
}
