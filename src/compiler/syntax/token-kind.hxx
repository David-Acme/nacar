#pragma once

#include <cstdint>

namespace nacar::syntax
{
enum class TokenKind : std::uint8_t
{
  whitespace,
  newline,
  lineComment,
  blockComment,
  byteOrderMark,
  identifier,
  integer,
  decimal,
  numberWithUnit,
  string,
  colorLiteral,
  keywordImport,
  keywordExport,
  keywordComponent,
  keywordState,
  keywordProperty,
  keywordIn,
  keywordOut,
  keywordInout,
  keywordPrivate,
  keywordCallback,
  keywordAction,
  keywordModel,
  keywordBy,
  keywordWhen,
  keywordFor,
  keywordAnimate,
  keywordWith,
  keywordIf,
  keywordEnter,
  keywordExit,
  keywordSlot,
  keywordPreview,
  keywordTest,
  keywordTrue,
  keywordFalse,
  plus,
  minus,
  star,
  slash,
  less,
  lessEqual,
  lessEqualGreater,
  greater,
  greaterEqual,
  equal,
  equalEqual,
  bangEqual,
  ampAmp,
  pipePipe,
  bang,
  question,
  colon,
  dot,
  comma,
  leftParen,
  rightParen,
  leftBrace,
  rightBrace,
  error,
  eof
};

enum class NodeKind : std::uint8_t
{
  tokenList,
  error,
  file,
  importDecl,
  componentDecl,
  stateDecl,
  componentInstance,
  propertyDecl,
  propertyAssignment,
  idAssignment,
  twoWayBinding,
  callbackDecl,
  actionDecl,
  parameter,
  modelDecl,
  animateMember,
  whenBlock,
  forBlock,
  literal,
  nameExpr,
  memberExpr,
  callExpr,
  unaryExpr,
  binaryExpr,
  parenExpr,
  conditionalExpr
};

constexpr bool isTrivia(TokenKind kind) noexcept
{
  return kind == TokenKind::whitespace || kind == TokenKind::newline ||
         kind == TokenKind::lineComment || kind == TokenKind::blockComment ||
         kind == TokenKind::byteOrderMark;
}
}
