#include "compiler/syntax/green.hxx"

#include "compiler/syntax/token-kind.hxx"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace nacar::syntax
{
namespace
{
constexpr auto BYTE_BITS = 8U;
constexpr auto LENGTH_BYTES = std::size_t{4};
constexpr auto ID_BYTES = std::size_t{8};
constexpr auto TAG_BYTES = std::size_t{1};

void appendNumber(std::string& key, std::uint64_t value, std::size_t bytes)
{
  for (auto shift = std::size_t{0}; shift < bytes; ++shift) {
    key.push_back(static_cast<char>((value >> (shift * BYTE_BITS)) & 0xFFU));
  }
}

void appendText(std::string& key, std::string_view text)
{
  appendNumber(key, text.size(), LENGTH_BYTES);
  key.append(text);
}

std::string tokenKey(const TokenParams& params)
{
  auto key = std::string{};
  key.push_back(static_cast<char>(params.kind));
  appendNumber(key, params.unitLength, LENGTH_BYTES);
  appendText(key, params.text);
  appendNumber(key, params.leadingTrivia.size(), LENGTH_BYTES);
  for (const auto& trivia : params.leadingTrivia) {
    key.push_back(static_cast<char>(trivia.kind));
    appendText(key, trivia.text);
  }
  return key;
}

std::string nodeKey(NodeKind kind, const std::vector<GreenElement>& children)
{
  auto key = std::string{};
  key.push_back(static_cast<char>(kind));
  appendNumber(key, children.size(), LENGTH_BYTES);
  for (const auto& child : children) {
    if (const auto* node = std::get_if<const GreenNode*>(&child)) {
      appendNumber(key, 0, TAG_BYTES);
      appendNumber(key, (*node)->id(), ID_BYTES);
    }
    else {
      appendNumber(key, 1, TAG_BYTES);
      appendNumber(key, std::get<const GreenToken*>(child)->id(), ID_BYTES);
    }
  }
  return key;
}

std::uint32_t lengthOf(const GreenElement& element)
{
  if (const auto* node = std::get_if<const GreenNode*>(&element)) {
    return (*node)->textLength();
  }
  return std::get<const GreenToken*>(element)->fullLength();
}
}

GreenToken::GreenToken(std::uint64_t id, TokenParams params)
    : id_{id}, kind_{params.kind}, text_{std::move(params.text)},
      leadingTrivia_{std::move(params.leadingTrivia)},
      unitLength_{params.unitLength}, triviaLength_{0}
{
  for (const auto& trivia : leadingTrivia_) {
    triviaLength_ += static_cast<std::uint32_t>(trivia.text.size());
  }
}

std::uint64_t GreenToken::id() const
{
  return id_;
}

TokenKind GreenToken::kind() const
{
  return kind_;
}

const std::string& GreenToken::text() const
{
  return text_;
}

const std::vector<GreenTrivia>& GreenToken::leadingTrivia() const
{
  return leadingTrivia_;
}

std::uint32_t GreenToken::unitLength() const
{
  return unitLength_;
}

std::uint32_t GreenToken::triviaLength() const
{
  return triviaLength_;
}

std::uint32_t GreenToken::fullLength() const
{
  return triviaLength_ + static_cast<std::uint32_t>(text_.size());
}

GreenNode::GreenNode(std::uint64_t id, NodeKind kind,
                     std::vector<GreenElement> children)
    : id_{id}, kind_{kind}, textLength_{0}, children_{std::move(children)}
{
  for (const auto& child : children_) {
    textLength_ += lengthOf(child);
  }
}

std::uint64_t GreenNode::id() const
{
  return id_;
}

NodeKind GreenNode::kind() const
{
  return kind_;
}

std::uint32_t GreenNode::textLength() const
{
  return textLength_;
}

const std::vector<GreenElement>& GreenNode::children() const
{
  return children_;
}

const GreenToken* GreenStore::token(TokenParams params)
{
  auto key = tokenKey(params);
  if (const auto found = tokenIndex_.find(key); found != tokenIndex_.end()) {
    return found->second;
  }
  tokens_.emplace_back(nextId_++, std::move(params));
  const auto* created = &tokens_.back();
  tokenIndex_.emplace(std::move(key), created);
  return created;
}

const GreenNode* GreenStore::node(NodeKind kind,
                                  std::vector<GreenElement> children)
{
  auto key = nodeKey(kind, children);
  if (const auto found = nodeIndex_.find(key); found != nodeIndex_.end()) {
    return found->second;
  }
  nodes_.emplace_back(nextId_++, kind, std::move(children));
  const auto* created = &nodes_.back();
  nodeIndex_.emplace(std::move(key), created);
  return created;
}

std::size_t GreenStore::tokenCount() const
{
  return tokens_.size();
}

std::size_t GreenStore::nodeCount() const
{
  return nodes_.size();
}
}
