#pragma once

#include "compiler/syntax/token-kind.hxx"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace nacar::syntax
{
class GreenNode;
class GreenToken;

using GreenElement = std::variant<const GreenNode*, const GreenToken*>;

struct GreenTrivia
{
  TokenKind kind = TokenKind::whitespace;
  std::string text;
};

struct TokenParams
{
  TokenKind kind = TokenKind::eof;
  std::string text;
  std::vector<GreenTrivia> leadingTrivia;
  std::uint32_t unitLength = 0;
};

class GreenToken
{
public:
  GreenToken(std::uint64_t id, TokenParams params);

  std::uint64_t id() const;
  TokenKind kind() const;
  const std::string& text() const;
  const std::vector<GreenTrivia>& leadingTrivia() const;
  std::uint32_t unitLength() const;
  std::uint32_t triviaLength() const;
  std::uint32_t fullLength() const;

private:
  std::uint64_t id_;
  TokenKind kind_;
  std::string text_;
  std::vector<GreenTrivia> leadingTrivia_;
  std::uint32_t unitLength_;
  std::uint32_t triviaLength_;
};

class GreenNode
{
public:
  GreenNode(std::uint64_t id, NodeKind kind,
            std::vector<GreenElement> children);

  std::uint64_t id() const;
  NodeKind kind() const;
  std::uint32_t textLength() const;
  const std::vector<GreenElement>& children() const;

private:
  std::uint64_t id_;
  NodeKind kind_;
  std::uint32_t textLength_;
  std::vector<GreenElement> children_;
};

class GreenStore
{
public:
  GreenStore() = default;
  GreenStore(const GreenStore&) = delete;
  GreenStore& operator=(const GreenStore&) = delete;
  GreenStore(GreenStore&&) = delete;
  GreenStore& operator=(GreenStore&&) = delete;
  ~GreenStore() = default;

  const GreenToken* token(TokenParams params);
  const GreenNode* node(NodeKind kind, std::vector<GreenElement> children);
  std::size_t tokenCount() const;
  std::size_t nodeCount() const;

private:
  std::uint64_t nextId_ = 0;
  std::deque<GreenToken> tokens_;
  std::deque<GreenNode> nodes_;
  std::unordered_map<std::string, const GreenToken*> tokenIndex_;
  std::unordered_map<std::string, const GreenNode*> nodeIndex_;
};
}
