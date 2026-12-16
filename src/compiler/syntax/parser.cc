#include "compiler/syntax/parser.hxx"

#include "compiler/syntax/green.hxx"
#include "compiler/syntax/lexer.hxx"
#include "compiler/syntax/line-index.hxx"
#include "compiler/syntax/syntax-errors.hxx"
#include "compiler/syntax/syntax-tree.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::syntax
{
namespace
{
constexpr auto BINARY_LEVEL_COUNT = std::size_t{6};

struct BinaryOperator
{
  std::size_t level = 0;
  TokenKind kind = TokenKind::plus;
};

constexpr auto BINARY_OPERATORS = std::to_array<BinaryOperator>({
    {.level = 0, .kind = TokenKind::pipePipe},
    {.level = 1, .kind = TokenKind::ampAmp},
    {.level = 2, .kind = TokenKind::equalEqual},
    {.level = 2, .kind = TokenKind::bangEqual},
    {.level = 3, .kind = TokenKind::less},
    {.level = 3, .kind = TokenKind::lessEqual},
    {.level = 3, .kind = TokenKind::greater},
    {.level = 3, .kind = TokenKind::greaterEqual},
    {.level = 4, .kind = TokenKind::plus},
    {.level = 4, .kind = TokenKind::minus},
    {.level = 5, .kind = TokenKind::star},
    {.level = 5, .kind = TokenKind::slash},
});

constexpr auto DECLARATION_KEYWORDS = std::to_array<TokenKind>(
    {TokenKind::keywordImport, TokenKind::keywordExport,
     TokenKind::keywordComponent, TokenKind::keywordState});

constexpr auto MEMBER_KEYWORDS = std::to_array<TokenKind>(
    {TokenKind::keywordProperty, TokenKind::keywordIn, TokenKind::keywordOut,
     TokenKind::keywordInout, TokenKind::keywordPrivate,
     TokenKind::keywordCallback, TokenKind::keywordAction,
     TokenKind::keywordModel, TokenKind::keywordAnimate, TokenKind::keywordWhen,
     TokenKind::keywordFor});

constexpr auto QUALIFIER_KEYWORDS = std::to_array<TokenKind>(
    {TokenKind::keywordIn, TokenKind::keywordOut, TokenKind::keywordInout,
     TokenKind::keywordPrivate});

constexpr auto NAME_FOLLOWERS = std::to_array<TokenKind>(
    {TokenKind::colon, TokenKind::lessEqualGreater, TokenKind::leftBrace});

template <std::size_t COUNT>
bool isOneOf(TokenKind kind, const std::array<TokenKind, COUNT>& kinds)
{
  return std::ranges::find(kinds, kind) != kinds.end();
}

bool isBinaryOperator(TokenKind kind, std::size_t level)
{
  return std::ranges::any_of(BINARY_OPERATORS,
                             [kind, level](const BinaryOperator& candidate) {
                               return candidate.level == level &&
                                      candidate.kind == kind;
                             });
}

bool hasNewline(const std::vector<GreenTrivia>& trivia)
{
  return std::ranges::any_of(trivia, [](const GreenTrivia& piece) {
    return piece.kind == TokenKind::newline;
  });
}

struct ParserToken
{
  TokenParams params;
  std::uint32_t begin = 0;
  std::uint32_t length = 0;
  bool startsLine = false;
};

class Parser
{
public:
  Parser(std::string_view source, const std::vector<Lexeme>& lexemes)
      : lines_{source}
  {
    auto pending = std::vector<GreenTrivia>{};
    for (const auto& lexeme : lexemes) {
      auto text = std::string{source.substr(lexeme.begin, lexeme.length)};
      if (isTrivia(lexeme.kind)) {
        pending.push_back(
            GreenTrivia{.kind = lexeme.kind, .text = std::move(text)});
        continue;
      }
      const auto startsLine = tokens_.empty() || hasNewline(pending);
      tokens_.push_back(
          ParserToken{.params =
                          TokenParams{.kind = lexeme.kind,
                                      .text = std::move(text),
                                      .leadingTrivia = std::exchange(
                                          pending, std::vector<GreenTrivia>{}),
                                      .unitLength = lexeme.unitLength},
                      .begin = lexeme.begin,
                      .length = lexeme.length,
                      .startsLine = startsLine});
    }
  }

  Result<ParseOutput> run(std::vector<Diagnostic> lexerDiagnostics)
  {
    builder_.startNode(NodeKind::file);
    while (kind() != TokenKind::eof) {
      if (kind() == TokenKind::keywordImport) {
        parseImport();
      }
      else if (isDeclarationStart()) {
        parseDeclaration();
      }
      else {
        parseStrayTopLevel();
      }
    }
    builder_.token(std::move(tokens_.back().params));
    builder_.finishNode();
    auto tree = builder_.finish();
    if (!tree) {
      return tl::unexpected(tree.error());
    }
    auto output = ParseOutput{.tree = std::move(*tree), .diagnostics = {}};
    const auto merged = mergeDiagnostics(std::move(lexerDiagnostics));
    output.diagnostics.reserve(merged.size());
    for (const auto& diagnostic : merged) {
      const auto position = lines_.lineColumnOf(diagnostic.begin);
      if (!position) {
        return tl::unexpected(position.error());
      }
      output.diagnostics.push_back(ParseDiagnostic{.code = diagnostic.code,
                                                   .begin = diagnostic.begin,
                                                   .length = diagnostic.length,
                                                   .position = *position});
    }
    return output;
  }

private:
  TokenKind kind() const { return kindAt(position_); }

  TokenKind kindAt(std::size_t index) const
  {
    return index < tokens_.size() ? tokens_[index].params.kind : TokenKind::eof;
  }

  bool startsLine(std::size_t index) const
  {
    return index < tokens_.size() && tokens_[index].startsLine;
  }

  bool isNameStart(std::size_t index) const
  {
    return kindAt(index) == TokenKind::identifier &&
           isOneOf(kindAt(index + 1), NAME_FOLLOWERS);
  }

  bool isLineMemberStart(std::size_t index) const
  {
    return startsLine(index) && isNameStart(index);
  }

  bool isMemberBoundary(std::size_t index) const
  {
    const auto current = kindAt(index);
    return current == TokenKind::rightBrace || current == TokenKind::eof ||
           isOneOf(current, DECLARATION_KEYWORDS) ||
           isOneOf(current, MEMBER_KEYWORDS) || isLineMemberStart(index);
  }

  bool isExpressionBoundary(std::size_t index) const
  {
    const auto current = kindAt(index);
    return isMemberBoundary(index) || current == TokenKind::rightParen ||
           current == TokenKind::comma || current == TokenKind::leftBrace;
  }

  bool isTopLevelBoundary(std::size_t index) const
  {
    return kindAt(index) == TokenKind::eof ||
           isOneOf(kindAt(index), DECLARATION_KEYWORDS);
  }

  bool isDeclarationStart() const
  {
    const auto current =
        kind() == TokenKind::keywordExport ? kindAt(position_ + 1) : kind();
    return current == TokenKind::keywordComponent ||
           current == TokenKind::keywordState;
  }

  bool isBodyTerminator() const
  {
    return kind() == TokenKind::eof || kind() == TokenKind::keywordImport ||
           isDeclarationStart();
  }

  bool enterNesting()
  {
    if (depth_ >= MAX_NESTING_DEPTH) {
      return false;
    }
    ++depth_;
    return true;
  }

  void leaveNesting() { --depth_; }

  void bump()
  {
    if (kind() == TokenKind::eof) {
      return;
    }
    builder_.token(std::move(tokens_[position_].params));
    ++position_;
  }

  void report(const ErrorDefinition& code)
  {
    if (kind() == TokenKind::error || position_ == reportedAt_) {
      return;
    }
    reportedAt_ = position_;
    if (diagnostics_.size() < MAX_PARSE_DIAGNOSTICS) {
      diagnostics_.push_back(Diagnostic{.code = &code,
                                        .begin = tokens_[position_].begin,
                                        .length = tokens_[position_].length});
    }
  }

  void missing(const ErrorDefinition& code)
  {
    report(code);
    builder_.startNode(NodeKind::error);
    builder_.finishNode();
  }

  bool expect(TokenKind expected, const ErrorDefinition& code)
  {
    if (kind() == expected) {
      bump();
      return true;
    }
    missing(code);
    return false;
  }

  void expectName()
  {
    if (kind() == TokenKind::identifier) {
      bump();
      return;
    }
    missing(syntax_errors::EXPECTED_NAME);
  }

  void parsePath()
  {
    expectName();
    while (kind() == TokenKind::dot) {
      bump();
      expectName();
    }
  }

  void skipToMemberBoundary()
  {
    while (!isMemberBoundary(position_)) {
      bump();
    }
  }

  void skipToExpressionBoundary()
  {
    while (!isExpressionBoundary(position_)) {
      bump();
    }
  }

  void skipToTopLevelBoundary()
  {
    while (!isTopLevelBoundary(position_)) {
      bump();
    }
  }

  void skipBlock()
  {
    builder_.startNode(NodeKind::error);
    auto open = std::uint32_t{1};
    while (open > 0 && kind() != TokenKind::eof) {
      if (kind() == TokenKind::leftBrace) {
        ++open;
      }
      else if (kind() == TokenKind::rightBrace) {
        --open;
      }
      bump();
    }
    builder_.finishNode();
  }

  void skipExpressionRegion(const ErrorDefinition& code)
  {
    report(code);
    builder_.startNode(NodeKind::error);
    skipToExpressionBoundary();
    builder_.finishNode();
  }

  void skipTooDeepRegion()
  {
    report(syntax_errors::NESTING_TOO_DEEP);
    builder_.startNode(NodeKind::error);
    auto open = std::uint32_t{0};
    while (!isMemberBoundary(position_) &&
           (open != 0 || !isExpressionBoundary(position_))) {
      if (kind() == TokenKind::leftParen) {
        ++open;
      }
      else if (kind() == TokenKind::rightParen) {
        --open;
      }
      bump();
    }
    builder_.finishNode();
  }

  void parseImport()
  {
    builder_.startNode(NodeKind::importDecl);
    bump();
    parsePath();
    expect(TokenKind::leftBrace, syntax_errors::EXPECTED_TOKEN);
    while (kind() == TokenKind::identifier) {
      bump();
      if (kind() != TokenKind::comma) {
        break;
      }
      bump();
    }
    expect(TokenKind::rightBrace, syntax_errors::EXPECTED_TOKEN);
    builder_.finishNode();
  }

  void parseDeclaration()
  {
    const auto isExport = kind() == TokenKind::keywordExport;
    const auto keyword = isExport ? kindAt(position_ + 1) : kind();
    builder_.startNode(keyword == TokenKind::keywordComponent
                           ? NodeKind::componentDecl
                           : NodeKind::stateDecl);
    if (isExport) {
      bump();
    }
    bump();
    expectName();
    expect(TokenKind::leftBrace, syntax_errors::EXPECTED_TOKEN);
    parseBody();
    builder_.finishNode();
  }

  void parseStrayTopLevel()
  {
    report(syntax_errors::UNEXPECTED_TOKEN);
    builder_.startNode(NodeKind::error);
    bump();
    skipToTopLevelBoundary();
    builder_.finishNode();
  }

  void parseBody()
  {
    if (!enterNesting()) {
      report(syntax_errors::NESTING_TOO_DEEP);
      skipBlock();
      return;
    }
    while (kind() != TokenKind::rightBrace) {
      if (isBodyTerminator()) {
        missing(syntax_errors::UNCLOSED_BLOCK);
        leaveNesting();
        return;
      }
      parseMember();
    }
    bump();
    leaveNesting();
  }

  void parseMember()
  {
    const auto current = kind();
    const auto next = kindAt(position_ + 1);
    if (current == TokenKind::keywordProperty ||
        (isOneOf(current, QUALIFIER_KEYWORDS) &&
         next == TokenKind::keywordProperty)) {
      parsePropertyDecl();
      return;
    }
    switch (current) {
      case TokenKind::keywordCallback:
        parseCallable(NodeKind::callbackDecl);
        return;
      case TokenKind::keywordAction:
        parseCallable(NodeKind::actionDecl);
        return;
      case TokenKind::keywordModel:
        parseModel();
        return;
      case TokenKind::keywordAnimate:
        parseAnimate();
        return;
      case TokenKind::keywordWhen:
        parseWhen();
        return;
      case TokenKind::keywordFor:
        parseFor();
        return;
      case TokenKind::identifier:
        if (next == TokenKind::colon) {
          if (tokens_[position_].params.text == "id") {
            parseIdAssignment();
          }
          else {
            parsePropertyAssignment();
          }
          return;
        }
        if (next == TokenKind::lessEqualGreater) {
          parseTwoWayBinding();
          return;
        }
        if (next == TokenKind::leftBrace) {
          parseComponentInstance();
          return;
        }
        break;
      default:
        break;
    }
    parseBadMember();
  }

  void parseBadMember()
  {
    report(syntax_errors::UNEXPECTED_TOKEN);
    builder_.startNode(NodeKind::error);
    bump();
    skipToMemberBoundary();
    builder_.finishNode();
  }

  void parsePropertyDecl()
  {
    builder_.startNode(NodeKind::propertyDecl);
    if (kind() != TokenKind::keywordProperty) {
      bump();
    }
    bump();
    expectName();
    expect(TokenKind::colon, syntax_errors::EXPECTED_TOKEN);
    expectName();
    if (kind() == TokenKind::equal) {
      bump();
      parseExpression();
    }
    builder_.finishNode();
  }

  void parseCallable(NodeKind nodeKind)
  {
    builder_.startNode(nodeKind);
    bump();
    expectName();
    parseParameters();
    builder_.finishNode();
  }

  void parseParameters()
  {
    if (!expect(TokenKind::leftParen, syntax_errors::EXPECTED_TOKEN)) {
      return;
    }
    while (kind() == TokenKind::identifier) {
      builder_.startNode(NodeKind::parameter);
      bump();
      expect(TokenKind::colon, syntax_errors::EXPECTED_TOKEN);
      expectName();
      builder_.finishNode();
      if (kind() != TokenKind::comma) {
        break;
      }
      bump();
    }
    expect(TokenKind::rightParen, syntax_errors::EXPECTED_TOKEN);
  }

  void parseModel()
  {
    builder_.startNode(NodeKind::modelDecl);
    bump();
    expectName();
    expect(TokenKind::colon, syntax_errors::EXPECTED_TOKEN);
    expectName();
    expect(TokenKind::keywordBy, syntax_errors::EXPECTED_TOKEN);
    expectName();
    builder_.finishNode();
  }

  void parseAnimate()
  {
    builder_.startNode(NodeKind::animateMember);
    bump();
    expectName();
    expect(TokenKind::keywordWith, syntax_errors::EXPECTED_TOKEN);
    parseExpression();
    builder_.finishNode();
  }

  void parseWhen()
  {
    builder_.startNode(NodeKind::whenBlock);
    bump();
    parseExpression();
    expect(TokenKind::leftBrace, syntax_errors::EXPECTED_TOKEN);
    parseBody();
    builder_.finishNode();
  }

  void parseFor()
  {
    builder_.startNode(NodeKind::forBlock);
    bump();
    expectName();
    expect(TokenKind::keywordIn, syntax_errors::EXPECTED_TOKEN);
    expectName();
    expect(TokenKind::leftBrace, syntax_errors::EXPECTED_TOKEN);
    parseBody();
    builder_.finishNode();
  }

  void parseIdAssignment()
  {
    builder_.startNode(NodeKind::idAssignment);
    bump();
    bump();
    expectName();
    builder_.finishNode();
  }

  void parsePropertyAssignment()
  {
    builder_.startNode(NodeKind::propertyAssignment);
    bump();
    bump();
    parseExpression();
    builder_.finishNode();
  }

  void parseTwoWayBinding()
  {
    builder_.startNode(NodeKind::twoWayBinding);
    bump();
    bump();
    parsePath();
    builder_.finishNode();
  }

  void parseComponentInstance()
  {
    builder_.startNode(NodeKind::componentInstance);
    bump();
    bump();
    parseBody();
    builder_.finishNode();
  }

  void parseExpression()
  {
    if (!enterNesting()) {
      skipTooDeepRegion();
      return;
    }
    const auto checkpoint = builder_.checkpoint();
    parseBinary(0);
    if (kind() == TokenKind::question) {
      builder_.startNodeAt(checkpoint, NodeKind::conditionalExpr);
      bump();
      parseExpression();
      expect(TokenKind::colon, syntax_errors::EXPECTED_TOKEN);
      parseExpression();
      builder_.finishNode();
    }
    leaveNesting();
  }

  void parseBinary(std::size_t level)
  {
    if (level == BINARY_LEVEL_COUNT) {
      parseUnary();
      return;
    }
    const auto checkpoint = builder_.checkpoint();
    parseBinary(level + 1);
    auto entered = std::uint32_t{0};
    while (isBinaryOperator(kind(), level)) {
      if (!enterNesting()) {
        skipTooDeepRegion();
        break;
      }
      ++entered;
      builder_.startNodeAt(checkpoint, NodeKind::binaryExpr);
      bump();
      parseBinary(level + 1);
      builder_.finishNode();
    }
    depth_ -= entered;
  }

  void parseUnary()
  {
    if (kind() != TokenKind::bang && kind() != TokenKind::minus) {
      parsePrimary();
      return;
    }
    if (!enterNesting()) {
      skipTooDeepRegion();
      return;
    }
    builder_.startNode(NodeKind::unaryExpr);
    bump();
    parseUnary();
    builder_.finishNode();
    leaveNesting();
  }

  void parsePrimary()
  {
    switch (kind()) {
      case TokenKind::integer:
      case TokenKind::decimal:
      case TokenKind::numberWithUnit:
      case TokenKind::string:
      case TokenKind::colorLiteral:
      case TokenKind::keywordTrue:
      case TokenKind::keywordFalse:
        builder_.startNode(NodeKind::literal);
        bump();
        builder_.finishNode();
        return;
      case TokenKind::leftParen:
        builder_.startNode(NodeKind::parenExpr);
        bump();
        parseExpression();
        expect(TokenKind::rightParen, syntax_errors::EXPECTED_TOKEN);
        builder_.finishNode();
        return;
      case TokenKind::identifier:
        if (!isLineMemberStart(position_)) {
          parsePathExpression();
          return;
        }
        break;
      default:
        break;
    }
    skipExpressionRegion(syntax_errors::EXPECTED_EXPRESSION);
  }

  void parsePathExpression()
  {
    auto last = position_;
    while (kindAt(last + 1) == TokenKind::dot &&
           kindAt(last + 2) == TokenKind::identifier) {
      last += 2;
    }
    const auto isCall = kindAt(last + 1) == TokenKind::leftParen;
    if (isCall) {
      builder_.startNode(NodeKind::callExpr);
    }
    builder_.startNode(last == position_ ? NodeKind::nameExpr
                                         : NodeKind::memberExpr);
    while (position_ <= last) {
      bump();
    }
    builder_.finishNode();
    if (isCall) {
      bump();
      parseArguments();
      expect(TokenKind::rightParen, syntax_errors::EXPECTED_TOKEN);
      builder_.finishNode();
    }
  }

  void parseArguments()
  {
    if (kind() == TokenKind::rightParen) {
      return;
    }
    parseExpression();
    while (kind() == TokenKind::comma) {
      bump();
      if (kind() == TokenKind::rightParen) {
        return;
      }
      parseExpression();
    }
  }

  std::vector<Diagnostic>
  mergeDiagnostics(std::vector<Diagnostic> lexerDiagnostics) const
  {
    const auto kept = std::min(lexerDiagnostics.size(),
                               static_cast<std::size_t>(MAX_PARSE_DIAGNOSTICS));
    std::ranges::partial_sort(lexerDiagnostics,
                              lexerDiagnostics.begin() +
                                  static_cast<std::ptrdiff_t>(kept),
                              {}, &Diagnostic::begin);
    lexerDiagnostics.resize(kept);
    auto merged = std::vector<Diagnostic>{};
    std::ranges::merge(lexerDiagnostics, diagnostics_,
                       std::back_inserter(merged), {}, &Diagnostic::begin,
                       &Diagnostic::begin);
    merged.resize(std::min(merged.size(),
                           static_cast<std::size_t>(MAX_PARSE_DIAGNOSTICS)));
    return merged;
  }

  LineIndex lines_;
  std::vector<ParserToken> tokens_;
  std::vector<Diagnostic> diagnostics_;
  TreeBuilder builder_;
  std::size_t position_ = 0;
  std::size_t reportedAt_ = std::numeric_limits<std::size_t>::max();
  std::uint32_t depth_ = 0;
};
}

Result<ParseOutput> parse(std::string_view source)
{
  auto lexed = lex(source);
  if (!lexed) {
    return tl::unexpected(lexed.error());
  }
  auto parser = Parser{source, lexed->lexemes};
  return parser.run(std::move(lexed->diagnostics));
}
}
