#include "compiler/syntax/lexer.hxx"

#include "compiler/syntax/syntax-errors.hxx"
#include "compiler/syntax/token-kind.hxx"

#include <array>
#include <cstddef>
#include <cstdint>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/text/utf8.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacar::syntax
{
namespace
{
struct KeywordEntry
{
  std::string_view text;
  TokenKind kind;
};

struct PunctuatorEntry
{
  std::string_view text;
  TokenKind kind;
};

constexpr std::string_view UTF8_BYTE_ORDER_MARK = "\xEF\xBB\xBF";

constexpr auto KEYWORDS = std::to_array<KeywordEntry>({
    {.text = "import", .kind = TokenKind::keywordImport},
    {.text = "export", .kind = TokenKind::keywordExport},
    {.text = "component", .kind = TokenKind::keywordComponent},
    {.text = "state", .kind = TokenKind::keywordState},
    {.text = "property", .kind = TokenKind::keywordProperty},
    {.text = "in", .kind = TokenKind::keywordIn},
    {.text = "out", .kind = TokenKind::keywordOut},
    {.text = "inout", .kind = TokenKind::keywordInout},
    {.text = "private", .kind = TokenKind::keywordPrivate},
    {.text = "callback", .kind = TokenKind::keywordCallback},
    {.text = "action", .kind = TokenKind::keywordAction},
    {.text = "model", .kind = TokenKind::keywordModel},
    {.text = "by", .kind = TokenKind::keywordBy},
    {.text = "when", .kind = TokenKind::keywordWhen},
    {.text = "for", .kind = TokenKind::keywordFor},
    {.text = "animate", .kind = TokenKind::keywordAnimate},
    {.text = "with", .kind = TokenKind::keywordWith},
    {.text = "if", .kind = TokenKind::keywordIf},
    {.text = "enter", .kind = TokenKind::keywordEnter},
    {.text = "exit", .kind = TokenKind::keywordExit},
    {.text = "slot", .kind = TokenKind::keywordSlot},
    {.text = "preview", .kind = TokenKind::keywordPreview},
    {.text = "test", .kind = TokenKind::keywordTest},
    {.text = "true", .kind = TokenKind::keywordTrue},
    {.text = "false", .kind = TokenKind::keywordFalse},
});

constexpr auto PUNCTUATORS = std::to_array<PunctuatorEntry>({
    {.text = "<=>", .kind = TokenKind::lessEqualGreater},
    {.text = "==", .kind = TokenKind::equalEqual},
    {.text = "!=", .kind = TokenKind::bangEqual},
    {.text = "<=", .kind = TokenKind::lessEqual},
    {.text = ">=", .kind = TokenKind::greaterEqual},
    {.text = "&&", .kind = TokenKind::ampAmp},
    {.text = "||", .kind = TokenKind::pipePipe},
    {.text = "+", .kind = TokenKind::plus},
    {.text = "-", .kind = TokenKind::minus},
    {.text = "*", .kind = TokenKind::star},
    {.text = "/", .kind = TokenKind::slash},
    {.text = "<", .kind = TokenKind::less},
    {.text = ">", .kind = TokenKind::greater},
    {.text = "=", .kind = TokenKind::equal},
    {.text = "!", .kind = TokenKind::bang},
    {.text = "?", .kind = TokenKind::question},
    {.text = ":", .kind = TokenKind::colon},
    {.text = ".", .kind = TokenKind::dot},
    {.text = ",", .kind = TokenKind::comma},
    {.text = "(", .kind = TokenKind::leftParen},
    {.text = ")", .kind = TokenKind::rightParen},
    {.text = "{", .kind = TokenKind::leftBrace},
    {.text = "}", .kind = TokenKind::rightBrace},
});

std::optional<TokenKind> keywordKind(std::string_view text)
{
  for (const auto& entry : KEYWORDS) {
    if (entry.text == text) {
      return entry.kind;
    }
  }
  return std::nullopt;
}

bool isAsciiLetter(std::uint8_t value)
{
  return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
}

bool isDigit(std::uint8_t value)
{
  return value >= '0' && value <= '9';
}

bool isIdentifierStart(std::uint8_t value)
{
  return isAsciiLetter(value) || value == '_';
}

bool isIdentifierPart(std::uint8_t value)
{
  return isIdentifierStart(value) || isDigit(value);
}

bool isBlank(std::uint8_t value)
{
  return value == ' ' || value == '\t';
}

class Scanner
{
public:
  explicit Scanner(std::string_view source) : source_{source} {}

  LexOutput run()
  {
    auto position = std::size_t{0};
    if (source_.starts_with(UTF8_BYTE_ORDER_MARK)) {
      add(TokenKind::byteOrderMark, 0, UTF8_BYTE_ORDER_MARK.size(), 0);
      position = UTF8_BYTE_ORDER_MARK.size();
    }
    while (position < source_.size()) {
      position = scanOne(position);
    }
    add(TokenKind::eof, source_.size(), source_.size(), 0);
    return std::move(output_);
  }

private:
  std::uint8_t byteAt(std::size_t index) const
  {
    return static_cast<std::uint8_t>(source_[index]);
  }

  bool matches(std::size_t index, char expected) const
  {
    return index < source_.size() &&
           byteAt(index) == static_cast<std::uint8_t>(expected);
  }

  std::size_t lineBreakLength(std::size_t index) const
  {
    if (matches(index, '\n')) {
      return 1;
    }
    if (matches(index, '\r') && matches(index + 1, '\n')) {
      return 2;
    }
    return 0;
  }

  std::size_t scanWhile(std::size_t index,
                        bool (*predicate)(std::uint8_t)) const
  {
    while (index < source_.size() && predicate(byteAt(index))) {
      ++index;
    }
    return index;
  }

  std::size_t lineCommentEnd(std::size_t index) const
  {
    while (index < source_.size() && lineBreakLength(index) == 0) {
      ++index;
    }
    return index;
  }

  void add(TokenKind kind, std::size_t begin, std::size_t end,
           std::size_t unitLength)
  {
    const auto length = end - begin;
    auto finalKind = kind;
    auto finalUnit = unitLength;
    if (length > MAX_TOKEN_BYTES) {
      diagnose(syntax_errors::TOKEN_TOO_LONG, begin, length);
      if (!isTrivia(kind)) {
        finalKind = TokenKind::error;
        finalUnit = 0;
      }
    }
    output_.lexemes.push_back(
        Lexeme{.kind = finalKind,
               .begin = static_cast<std::uint32_t>(begin),
               .length = static_cast<std::uint32_t>(length),
               .unitLength = static_cast<std::uint32_t>(finalUnit)});
  }

  void diagnose(const ErrorDefinition& code, std::size_t begin,
                std::size_t length)
  {
    output_.diagnostics.push_back(
        Diagnostic{.code = &code,
                   .begin = static_cast<std::uint32_t>(begin),
                   .length = static_cast<std::uint32_t>(length)});
  }

  void reportInvalidUtf8(std::size_t begin, std::size_t end)
  {
    auto index = begin;
    while (index < end) {
      const auto decoded = decodeUtf8(source_.substr(index, end - index));
      if (!decoded) {
        diagnose(syntax_errors::INVALID_UTF8, index, 1);
        return;
      }
      index += decoded->size;
    }
  }

  std::size_t scanOne(std::size_t begin)
  {
    const auto value = byteAt(begin);
    if (isBlank(value)) {
      const auto end = scanWhile(begin, isBlank);
      add(TokenKind::whitespace, begin, end, 0);
      return end;
    }
    if (const auto length = lineBreakLength(begin); length > 0) {
      add(TokenKind::newline, begin, begin + length, 0);
      return begin + length;
    }
    if (value == '/' && matches(begin + 1, '/')) {
      const auto end = lineCommentEnd(begin + 2);
      reportInvalidUtf8(begin, end);
      add(TokenKind::lineComment, begin, end, 0);
      return end;
    }
    if (value == '/' && matches(begin + 1, '*')) {
      return scanBlockComment(begin);
    }
    if (isIdentifierStart(value)) {
      const auto end = scanWhile(begin, isIdentifierPart);
      const auto kind = keywordKind(source_.substr(begin, end - begin));
      add(kind.value_or(TokenKind::identifier), begin, end, 0);
      return end;
    }
    if (isDigit(value)) {
      return scanNumber(begin);
    }
    if (value == '"') {
      return scanString(begin);
    }
    if (value == '#') {
      return scanColor(begin);
    }
    return scanPunctuator(begin);
  }

  std::size_t scanBlockComment(std::size_t begin)
  {
    const auto close = source_.find("*/", begin + 2);
    const auto end =
        close == std::string_view::npos ? source_.size() : close + 2;
    if (close == std::string_view::npos) {
      diagnose(syntax_errors::UNTERMINATED_COMMENT, begin, end - begin);
    }
    reportInvalidUtf8(begin, end);
    add(TokenKind::blockComment, begin, end, 0);
    return end;
  }

  std::size_t scanNumber(std::size_t begin)
  {
    auto index = scanWhile(begin, isDigit);
    auto kind = TokenKind::integer;
    if (matches(index, '.') && index + 1 < source_.size() &&
        isDigit(byteAt(index + 1))) {
      index = scanWhile(index + 1, isDigit);
      kind = TokenKind::decimal;
    }
    if (index < source_.size() && isIdentifierStart(byteAt(index))) {
      const auto end = scanWhile(index, isIdentifierPart);
      add(TokenKind::numberWithUnit, begin, end, end - index);
      return end;
    }
    add(kind, begin, index, 0);
    return index;
  }

  std::size_t scanColor(std::size_t begin)
  {
    const auto end = scanWhile(begin + 1, isIdentifierPart);
    add(TokenKind::colorLiteral, begin, end, 0);
    return end;
  }

  std::size_t scanString(std::size_t begin)
  {
    auto index = begin + 1;
    auto closed = false;
    auto valid = true;
    auto escapeReported = false;
    auto utf8Reported = false;
    while (index < source_.size() && lineBreakLength(index) == 0 && !closed) {
      const auto value = byteAt(index);
      if (value == '"') {
        ++index;
        closed = true;
      }
      else if (value == '\\') {
        if (matches(index + 1, '"') || matches(index + 1, '\\')) {
          index += 2;
        }
        else {
          valid = false;
          if (!escapeReported) {
            diagnose(syntax_errors::INVALID_ESCAPE, index, 1);
            escapeReported = true;
          }
          ++index;
        }
      }
      else if (value >= 0x80) {
        const auto decoded = decodeUtf8(source_.substr(index));
        if (decoded) {
          index += decoded->size;
        }
        else {
          valid = false;
          if (!utf8Reported) {
            diagnose(syntax_errors::INVALID_UTF8, index, 1);
            utf8Reported = true;
          }
          ++index;
        }
      }
      else {
        ++index;
      }
    }
    if (!closed) {
      valid = false;
      diagnose(syntax_errors::UNTERMINATED_STRING, begin, index - begin);
    }
    add(valid ? TokenKind::string : TokenKind::error, begin, index, 0);
    return index;
  }

  std::size_t scanPunctuator(std::size_t begin)
  {
    const auto rest = source_.substr(begin);
    for (const auto& entry : PUNCTUATORS) {
      if (rest.starts_with(entry.text)) {
        add(entry.kind, begin, begin + entry.text.size(), 0);
        return begin + entry.text.size();
      }
    }
    const auto decoded = decodeUtf8(rest);
    if (!decoded) {
      diagnose(syntax_errors::INVALID_UTF8, begin, 1);
      add(TokenKind::error, begin, begin + 1, 0);
      return begin + 1;
    }
    diagnose(syntax_errors::UNEXPECTED_CHARACTER, begin, decoded->size);
    add(TokenKind::error, begin, begin + decoded->size, 0);
    return begin + decoded->size;
  }

  std::string_view source_;
  LexOutput output_;
};
}

Result<LexOutput> lex(std::string_view source)
{
  if (source.size() > MAX_SOURCE_BYTES) {
    return fail(syntax_errors::SOURCE_TOO_LARGE,
                "source has " + std::to_string(source.size()) + " bytes");
  }
  return Scanner{source}.run();
}
}
