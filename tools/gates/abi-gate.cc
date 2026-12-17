#include "gates/abi-gate.hxx"

#include "gates/file-tree.hxx"
#include "gates/gate-errors.hxx"
#include "gates/source-scanner.hxx"
#include "gates/violation.hxx"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto HEADER_PATH = std::string_view{"include/nacar/nacar.h"};
constexpr auto LIST_PATH = std::string_view{"abi/nacar.abi"};
constexpr auto DOCS_PATH = std::string_view{"docs/reference/gates/abi.md"};
constexpr auto API_MARK = std::string_view{"NACAR_API"};

bool isPunct(const Token& token, std::string_view text)
{
  return token.kind == TokenKind::punctuator && token.text == text;
}

bool isTypeToken(const Token& token)
{
  return token.kind == TokenKind::identifier || isPunct(token, "*");
}

bool isAllowed(const Token& token, bool withParens)
{
  if (token.kind == TokenKind::identifier) {
    return true;
  }
  if (token.kind != TokenKind::punctuator) {
    return false;
  }
  return token.text == "*" ||
         (withParens &&
          (token.text == "(" || token.text == ")" || token.text == ","));
}

bool hasIdentifier(const std::vector<Token>& tokens)
{
  return std::ranges::any_of(tokens, [](const Token& token) {
    return token.kind == TokenKind::identifier;
  });
}

std::size_t punctCount(const std::vector<Token>& tokens, std::string_view text)
{
  return static_cast<std::size_t>(
      std::ranges::count_if(tokens, [text](const Token& token) {
        return isPunct(token, text);
      }));
}

std::size_t punctIndex(const std::vector<Token>& tokens, std::string_view text)
{
  return static_cast<std::size_t>(
      std::ranges::find_if(tokens,
                           [text](const Token& token) {
                             return isPunct(token, text);
                           }) -
      tokens.begin());
}

tl::unexpected<Error> unsupported(std::size_t line)
{
  return fail(gate_errors::UNSUPPORTED_DECLARATION, std::to_string(line));
}

std::vector<Token> significantTokens(const std::vector<Token>& tokens)
{
  auto kept = std::vector<Token>{};
  auto lineStart = true;
  auto directive = false;
  for (const auto& token : tokens) {
    if (token.kind == TokenKind::endOfLine) {
      lineStart = true;
      directive = false;
      continue;
    }
    directive = directive || (lineStart && isPunct(token, "#"));
    lineStart = false;
    if (!directive) {
      kept.push_back(token);
    }
  }
  return kept;
}

bool spacedBetween(std::string_view previous, std::string_view current)
{
  return previous != "(" && current != "*" && current != "," &&
         current != ")" && current != "(";
}

std::string render(const std::vector<Token>& tokens)
{
  auto text = std::string{};
  auto previous = std::string_view{};
  for (const auto& token : tokens) {
    if (!previous.empty() && spacedBetween(previous, token.text)) {
      text += ' ';
    }
    text += token.text;
    previous = token.text;
  }
  return text;
}

struct ParameterListSpec
{
  const std::vector<Token>& tokens;
  std::size_t begin;
  std::size_t end;
};

bool validParameters(ParameterListSpec spec)
{
  if (spec.begin == spec.end) {
    return true;
  }
  auto segmentEmpty = true;
  auto segmentHasType = false;
  for (auto index = spec.begin; index < spec.end; ++index) {
    if (isPunct(spec.tokens[index], ",")) {
      if (segmentEmpty || !segmentHasType) {
        return false;
      }
      segmentEmpty = true;
      segmentHasType = false;
      continue;
    }
    if (!isTypeToken(spec.tokens[index])) {
      return false;
    }
    segmentEmpty = false;
    segmentHasType =
        segmentHasType || spec.tokens[index].kind == TokenKind::identifier;
  }
  return !segmentEmpty && segmentHasType;
}

bool isPrototype(const std::vector<Token>& tokens)
{
  if (tokens.size() < 3 || punctCount(tokens, "(") != 1 ||
      punctCount(tokens, ")") != 1 || !isPunct(tokens.back(), ")")) {
    return false;
  }
  const auto open = punctIndex(tokens, "(");
  if (open < 2 || tokens[open - 1].kind != TokenKind::identifier) {
    return false;
  }
  for (auto index = std::size_t{0}; index < open; ++index) {
    if (!isTypeToken(tokens[index])) {
      return false;
    }
  }
  return validParameters(ParameterListSpec{.tokens = tokens,
                                           .begin = open + 1,
                                           .end = tokens.size() - 1});
}

std::optional<std::int64_t> integerValue(std::string_view text)
{
  const auto negative = text.starts_with('-');
  if (negative) {
    text.remove_prefix(1);
  }
  auto base = 10;
  if (text.starts_with("0x") || text.starts_with("0X")) {
    base = 16;
    text.remove_prefix(2);
  }
  while (!text.empty() && (text.back() == 'u' || text.back() == 'U' ||
                           text.back() == 'l' || text.back() == 'L')) {
    text.remove_suffix(1);
  }
  if (text.empty() || (base == 10 && text.size() > 1 && text.front() == '0')) {
    return std::nullopt;
  }
  auto magnitude = std::int64_t{0};
  const auto end = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), end, magnitude, base);
  if (parsed.ec != std::errc{} || parsed.ptr != end) {
    return std::nullopt;
  }
  return negative ? -magnitude : magnitude;
}

class SignatureParser
{
public:
  explicit SignatureParser(std::vector<Token> tokens)
      : tokens_{std::move(tokens)}
  {
  }

  Result<std::vector<Signature>> run()
  {
    while (next_ < tokens_.size()) {
      if (const auto parsed = declaration(); !parsed) {
        return tl::unexpected<Error>{parsed.error()};
      }
    }
    if (depth_ != 0) {
      return unsupported(lineAt(tokens_.size()));
    }
    return std::move(signatures_);
  }

private:
  bool kindAt(std::size_t index, TokenKind kind) const
  {
    return index < tokens_.size() && tokens_[index].kind == kind;
  }

  bool isPunctAt(std::size_t index, std::string_view text) const
  {
    return index < tokens_.size() && isPunct(tokens_[index], text);
  }

  bool isWordAt(std::size_t index, std::string_view text) const
  {
    return kindAt(index, TokenKind::identifier) && tokens_[index].text == text;
  }

  std::size_t lineAt(std::size_t index) const
  {
    if (tokens_.empty()) {
      return 0;
    }
    return tokens_[std::min(index, tokens_.size() - 1)].line;
  }

  bool tagDefinitionAhead() const
  {
    return (isWordAt(next_, "struct") || isWordAt(next_, "enum")) &&
           kindAt(next_ + 1, TokenKind::identifier) &&
           isPunctAt(next_ + 2, "{");
  }

  bool forwardStructAhead() const
  {
    return isWordAt(next_, "struct") &&
           kindAt(next_ + 1, TokenKind::identifier) &&
           isPunctAt(next_ + 2, ";");
  }

  Result<void> declaration()
  {
    if (isWordAt(next_, "extern")) {
      return linkageOpen();
    }
    if (isPunctAt(next_, "}") && depth_ > 0) {
      --depth_;
      ++next_;
      return {};
    }
    if (isWordAt(next_, API_MARK)) {
      ++next_;
    }
    if (tagDefinitionAhead()) {
      return definition();
    }
    if (forwardStructAhead()) {
      signatures_.push_back(
          Signature{.line = tokens_[next_].line,
                    .text = "struct " + tokens_[next_ + 1].text + ";"});
      next_ += 3;
      return {};
    }
    return prototype();
  }

  Result<void> linkageOpen()
  {
    if (!kindAt(next_ + 1, TokenKind::literal) || !isPunctAt(next_ + 2, "{")) {
      return unsupported(lineAt(next_));
    }
    next_ += 3;
    ++depth_;
    return {};
  }

  Result<void> definition()
  {
    const auto line = tokens_[next_].line;
    const auto isEnum = isWordAt(next_, "enum");
    const auto head =
        std::string{isEnum ? "enum " : "struct "} + tokens_[next_ + 1].text;
    next_ += 3;
    const auto body = isEnum ? enumBody() : structBody();
    if (!body) {
      return tl::unexpected<Error>{body.error()};
    }
    if (!isPunctAt(next_, ";")) {
      return unsupported(lineAt(next_));
    }
    ++next_;
    signatures_.push_back(Signature{.line = line, .text = head + " " + *body});
    return {};
  }

  Result<std::string> structBody()
  {
    auto body = std::string{"{"};
    while (!isPunctAt(next_, "}")) {
      const auto member = declarationTokens(false);
      if (!member) {
        return tl::unexpected<Error>{member.error()};
      }
      if (!hasIdentifier(*member)) {
        return unsupported(lineAt(next_ - 1));
      }
      body += " " + render(*member) + ";";
    }
    ++next_;
    return body + " }";
  }

  Result<std::string> enumBody()
  {
    auto entries = std::vector<std::string>{};
    auto value = std::int64_t{0};
    while (!isPunctAt(next_, "}")) {
      if (!kindAt(next_, TokenKind::identifier)) {
        return unsupported(lineAt(next_));
      }
      const auto name = tokens_[next_].text;
      ++next_;
      if (isPunctAt(next_, "=")) {
        const auto parsed = explicitValue();
        if (!parsed) {
          return tl::unexpected<Error>{parsed.error()};
        }
        value = *parsed;
      }
      entries.push_back(name + " = " + std::to_string(value));
      ++value;
      if (isPunctAt(next_, ",")) {
        ++next_;
      }
      else if (!isPunctAt(next_, "}")) {
        return unsupported(lineAt(next_));
      }
    }
    ++next_;
    auto body = std::string{"{"};
    for (auto index = std::size_t{0}; index < entries.size(); ++index) {
      body += index == 0 ? " " : ", ";
      body += entries[index];
    }
    return body + " }";
  }

  Result<std::int64_t> explicitValue()
  {
    ++next_;
    auto text = std::string{};
    if (isPunctAt(next_, "-")) {
      text = "-";
      ++next_;
    }
    if (!kindAt(next_, TokenKind::number)) {
      return unsupported(lineAt(next_));
    }
    text += tokens_[next_].text;
    const auto parsed = integerValue(text);
    if (!parsed) {
      return unsupported(lineAt(next_));
    }
    ++next_;
    return *parsed;
  }

  Result<void> prototype()
  {
    const auto line = lineAt(next_);
    const auto tokens = declarationTokens(true);
    if (!tokens) {
      return tl::unexpected<Error>{tokens.error()};
    }
    if (!isPrototype(*tokens)) {
      return unsupported(line);
    }
    signatures_.push_back(Signature{.line = line, .text = render(*tokens)});
    return {};
  }

  Result<std::vector<Token>> declarationTokens(bool withParens)
  {
    auto collected = std::vector<Token>{};
    while (!isPunctAt(next_, ";")) {
      if (next_ >= tokens_.size() || !isAllowed(tokens_[next_], withParens)) {
        return unsupported(lineAt(next_));
      }
      collected.push_back(tokens_[next_]);
      ++next_;
    }
    ++next_;
    return collected;
  }

  std::vector<Token> tokens_;
  std::size_t next_ = 0;
  std::size_t depth_ = 0;
  std::vector<Signature> signatures_;
};

std::vector<Signature> listLines(std::string_view text)
{
  auto lines = std::vector<Signature>{};
  auto line = std::size_t{1};
  while (!text.empty()) {
    const auto end = text.find('\n');
    auto content = text.substr(0, end);
    if (content.ends_with('\r')) {
      content.remove_suffix(1);
    }
    if (!content.empty()) {
      lines.push_back(Signature{.line = line, .text = std::string{content}});
    }
    if (end == std::string_view::npos) {
      break;
    }
    text.remove_prefix(end + 1);
    ++line;
  }
  return lines;
}
}

Result<std::vector<Signature>> abiSignatures(std::string_view headerText)
{
  const auto scanned = scanSource(headerText);
  if (!scanned) {
    return tl::unexpected<Error>{scanned.error()};
  }
  return SignatureParser{significantTokens(tokenize(scanned->code))}.run();
}

std::vector<Violation> checkAbi(std::string_view headerText,
                                std::string_view listText)
{
  const auto signatures = abiSignatures(headerText);
  if (!signatures) {
    return {Violation{.path = std::string{HEADER_PATH},
                      .line = errorLine(signatures.error()),
                      .message =
                          std::string{signatures.error().definition->message}}};
  }
  const auto listed = listLines(listText);
  auto declared = std::set<std::string>{};
  for (const auto& signature : *signatures) {
    declared.insert(signature.text);
  }
  auto listedTexts = std::set<std::string>{};
  for (const auto& line : listed) {
    listedTexts.insert(line.text);
  }
  auto violations = std::vector<Violation>{};
  for (const auto& line : listed) {
    if (!declared.contains(line.text)) {
      violations.push_back(
          Violation{.path = std::string{LIST_PATH},
                    .line = line.line,
                    .message = "removed or changed, missing from nacar.h: " +
                               line.text});
    }
  }
  for (const auto& signature : *signatures) {
    if (!listedTexts.contains(signature.text)) {
      violations.push_back(Violation{.path = std::string{HEADER_PATH},
                                     .line = signature.line,
                                     .message = "added or changed, not in " +
                                                std::string{LIST_PATH} +
                                                " (add this line there, see " +
                                                std::string{DOCS_PATH} +
                                                "): " + signature.text});
    }
  }
  return violations;
}

Result<std::vector<Violation>> checkAbiTree(const std::filesystem::path& root)
{
  const auto header = readFile(root / std::filesystem::path{HEADER_PATH});
  if (!header) {
    return tl::unexpected<Error>{header.error()};
  }
  const auto list = readFile(root / std::filesystem::path{LIST_PATH});
  if (!list) {
    return tl::unexpected<Error>{list.error()};
  }
  return checkAbi(*header, *list);
}
}
