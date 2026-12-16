#pragma once

#include "compiler/syntax/green.hxx"
#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace nacar::syntax
{
class SyntaxNode;
class SyntaxToken;
class SyntaxTree;
class TreeBuilder;
struct RedData;

using SyntaxElement = std::variant<SyntaxNode, SyntaxToken>;

class SyntaxToken
{
public:
  TokenKind kind() const;
  std::uint32_t offset() const;
  std::uint32_t length() const;
  std::uint32_t textOffset() const;
  std::uint32_t textLength() const;
  std::uint32_t unitLength() const;
  std::string_view text() const;
  std::string fullText() const;
  const std::vector<GreenTrivia>& leadingTrivia() const;
  std::optional<SyntaxNode> parent() const;
  const GreenToken* green() const;

private:
  friend class SyntaxNode;
  explicit SyntaxToken(std::shared_ptr<const RedData> data);

  std::shared_ptr<const RedData> data_;
};

class SyntaxNode
{
public:
  NodeKind kind() const;
  std::uint32_t offset() const;
  std::uint32_t length() const;
  std::optional<SyntaxNode> parent() const;
  std::vector<SyntaxElement> children() const;
  std::string text() const;
  const GreenNode* green() const;

private:
  friend class SyntaxTree;
  friend class SyntaxToken;
  friend class TreeBuilder;
  explicit SyntaxNode(std::shared_ptr<const RedData> data);

  std::shared_ptr<const RedData> data_;
};

class SyntaxTree
{
public:
  SyntaxNode root() const;

private:
  friend class TreeBuilder;
  explicit SyntaxTree(SyntaxNode root);

  SyntaxNode root_;
};

class TreeBuilder
{
public:
  TreeBuilder();

  void startNode(NodeKind kind);
  std::size_t checkpoint() const;
  void startNodeAt(std::size_t position, NodeKind kind);
  void token(TokenParams params);
  void finishNode();
  Result<SyntaxTree> finish();

private:
  struct OpenNode
  {
    NodeKind kind = NodeKind::tokenList;
    std::vector<GreenElement> children;
  };

  std::shared_ptr<GreenStore> store_;
  std::vector<OpenNode> open_;
  std::vector<const GreenNode*> roots_;
  bool valid_ = true;
};

Result<SyntaxTree> buildTokenList(std::string_view source,
                                  const std::vector<Lexeme>& lexemes);
}
