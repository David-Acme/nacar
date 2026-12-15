#include "compiler/syntax/syntax-tree.hxx"

#include "compiler/syntax/green.hxx"
#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/syntax-errors.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace nacar::syntax
{
struct RedData
{
  GreenElement green;
  std::shared_ptr<const RedData> parent;
  std::shared_ptr<const GreenStore> store;
  std::uint32_t offset = 0;
};

namespace
{
std::uint32_t lengthOf(const GreenElement& element)
{
  if (const auto* node = std::get_if<const GreenNode*>(&element)) {
    return (*node)->textLength();
  }
  return std::get<const GreenToken*>(element)->fullLength();
}

void appendFullText(const GreenElement& root, std::string& out)
{
  auto pending = std::vector<GreenElement>{root};
  while (!pending.empty()) {
    const auto element = pending.back();
    pending.pop_back();
    if (const auto* node = std::get_if<const GreenNode*>(&element)) {
      const auto& children = (*node)->children();
      pending.insert(pending.end(), children.rbegin(), children.rend());
      continue;
    }
    const auto* token = std::get<const GreenToken*>(element);
    for (const auto& trivia : token->leadingTrivia()) {
      out.append(trivia.text);
    }
    out.append(token->text());
  }
}
}

TokenKind SyntaxToken::kind() const
{
  return std::get<const GreenToken*>(data_->green)->kind();
}

std::uint32_t SyntaxToken::offset() const
{
  return data_->offset;
}

std::uint32_t SyntaxToken::length() const
{
  return std::get<const GreenToken*>(data_->green)->fullLength();
}

std::uint32_t SyntaxToken::textOffset() const
{
  return data_->offset +
         std::get<const GreenToken*>(data_->green)->triviaLength();
}

std::uint32_t SyntaxToken::textLength() const
{
  return static_cast<std::uint32_t>(
      std::get<const GreenToken*>(data_->green)->text().size());
}

std::uint32_t SyntaxToken::unitLength() const
{
  return std::get<const GreenToken*>(data_->green)->unitLength();
}

std::string_view SyntaxToken::text() const
{
  return std::get<const GreenToken*>(data_->green)->text();
}

std::string SyntaxToken::fullText() const
{
  auto out = std::string{};
  appendFullText(data_->green, out);
  return out;
}

const std::vector<GreenTrivia>& SyntaxToken::leadingTrivia() const
{
  return std::get<const GreenToken*>(data_->green)->leadingTrivia();
}

std::optional<SyntaxNode> SyntaxToken::parent() const
{
  if (!data_->parent) {
    return std::nullopt;
  }
  return SyntaxNode{data_->parent};
}

const GreenToken* SyntaxToken::green() const
{
  return std::get<const GreenToken*>(data_->green);
}

SyntaxToken::SyntaxToken(std::shared_ptr<const RedData> data)
    : data_{std::move(data)}
{
}

NodeKind SyntaxNode::kind() const
{
  return std::get<const GreenNode*>(data_->green)->kind();
}

std::uint32_t SyntaxNode::offset() const
{
  return data_->offset;
}

std::uint32_t SyntaxNode::length() const
{
  return std::get<const GreenNode*>(data_->green)->textLength();
}

std::optional<SyntaxNode> SyntaxNode::parent() const
{
  if (!data_->parent) {
    return std::nullopt;
  }
  return SyntaxNode{data_->parent};
}

std::vector<SyntaxElement> SyntaxNode::children() const
{
  auto out = std::vector<SyntaxElement>{};
  auto offset = data_->offset;
  for (const auto& child :
       std::get<const GreenNode*>(data_->green)->children()) {
    auto data = std::make_shared<RedData>(RedData{.green = child,
                                                  .parent = data_,
                                                  .store = nullptr,
                                                  .offset = offset});
    offset += lengthOf(child);
    if (std::holds_alternative<const GreenNode*>(child)) {
      out.emplace_back(SyntaxNode{std::move(data)});
    }
    else {
      out.emplace_back(SyntaxToken{std::move(data)});
    }
  }
  return out;
}

std::string SyntaxNode::text() const
{
  auto out = std::string{};
  appendFullText(data_->green, out);
  return out;
}

const GreenNode* SyntaxNode::green() const
{
  return std::get<const GreenNode*>(data_->green);
}

SyntaxNode::SyntaxNode(std::shared_ptr<const RedData> data)
    : data_{std::move(data)}
{
}

SyntaxNode SyntaxTree::root() const
{
  return root_;
}

SyntaxTree::SyntaxTree(SyntaxNode root) : root_{std::move(root)} {}

TreeBuilder::TreeBuilder() : store_{std::make_shared<GreenStore>()} {}

void TreeBuilder::startNode(NodeKind kind)
{
  open_.push_back(OpenNode{.kind = kind, .children = {}});
}

std::size_t TreeBuilder::checkpoint() const
{
  return open_.empty() ? 0 : open_.back().children.size();
}

void TreeBuilder::startNodeAt(std::size_t position, NodeKind kind)
{
  if (open_.empty() || position > open_.back().children.size()) {
    valid_ = false;
    return;
  }
  auto& children = open_.back().children;
  const auto first = children.begin() + static_cast<std::ptrdiff_t>(position);
  auto moved = std::vector<GreenElement>(first, children.end());
  children.erase(first, children.end());
  open_.push_back(OpenNode{.kind = kind, .children = std::move(moved)});
}

void TreeBuilder::token(TokenParams params)
{
  if (open_.empty()) {
    valid_ = false;
    return;
  }
  open_.back().children.emplace_back(store_->token(std::move(params)));
}

void TreeBuilder::finishNode()
{
  if (open_.empty()) {
    valid_ = false;
    return;
  }
  auto done = std::move(open_.back());
  open_.pop_back();
  const auto* node = store_->node(done.kind, std::move(done.children));
  if (open_.empty()) {
    roots_.push_back(node);
  }
  else {
    open_.back().children.emplace_back(node);
  }
}

Result<SyntaxTree> TreeBuilder::finish()
{
  if (!valid_ || !open_.empty() || roots_.size() != 1) {
    return fail(syntax_errors::UNBALANCED_BUILDER,
                "expected exactly one root node with every node closed");
  }
  auto root = std::make_shared<RedData>(RedData{.green = roots_.front(),
                                                .parent = nullptr,
                                                .store = store_,
                                                .offset = 0});
  return SyntaxTree{SyntaxNode{std::move(root)}};
}

Result<SyntaxTree> buildTokenList(std::string_view source,
                                  const std::vector<Lexeme>& lexemes)
{
  auto builder = TreeBuilder{};
  builder.startNode(NodeKind::tokenList);
  auto pending = std::vector<GreenTrivia>{};
  for (const auto& lexeme : lexemes) {
    if (lexeme.begin > source.size() ||
        lexeme.length > source.size() - lexeme.begin) {
      return fail(syntax_errors::OFFSET_OUT_OF_RANGE,
                  "lexeme at " + std::to_string(lexeme.begin) +
                      " is outside the source");
    }
    auto text = std::string{source.substr(lexeme.begin, lexeme.length)};
    if (isTrivia(lexeme.kind)) {
      pending.push_back(
          GreenTrivia{.kind = lexeme.kind, .text = std::move(text)});
      continue;
    }
    builder.token(TokenParams{.kind = lexeme.kind,
                              .text = std::move(text),
                              .leadingTrivia = std::move(pending),
                              .unitLength = lexeme.unitLength});
    pending.clear();
  }
  builder.finishNode();
  auto tree = builder.finish();
  if (!tree) {
    return tree;
  }
  if (tree->root().text() != source) {
    return fail(syntax_errors::LEXEME_MISMATCH,
                "the tree text has " + std::to_string(tree->root().length()) +
                    " bytes and the source has " +
                    std::to_string(source.size()));
  }
  return tree;
}
}
