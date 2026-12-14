#include "source-scanner.hxx"
#include "gate-errors.hxx"
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr std::size_t MAX_DELIMITER_LENGTH = 16;
constexpr std::string_view EMPTY_LITERAL_MARK = "\"\"";
constexpr std::string_view HEADER_NAME_MARK = "<header-name>";
constexpr auto RAW_PREFIXES =
    std::array<std::string_view, 5>{"R", "LR", "uR", "UR", "u8R"};
constexpr auto STRING_PREFIXES =
    std::array<std::string_view, 4>{"L", "u", "U", "u8"};

enum class Directive { none, hash, include };

bool isSpace(char value)
{
  return value == ' ' || value == '\t' || value == '\r' || value == '\f' ||
         value == '\v';
}

bool isDigit(char value)
{
  return value >= '0' && value <= '9';
}

bool isIdentifierStart(char value)
{
  return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
         value == '_' || static_cast<unsigned char>(value) >= 0x80;
}

bool isIdentifierPart(char value)
{
  return isIdentifierStart(value) || isDigit(value);
}

bool isExponentMark(char value)
{
  return value == 'e' || value == 'E' || value == 'p' || value == 'P';
}

bool isDelimiterCharacter(char value)
{
  return static_cast<unsigned char>(value) < 0x80 && value != ' ' &&
         value != '(' && value != ')' && value != '\\' && value != '\t' &&
         value != '\v' && value != '\f' && value != '\n';
}

bool isRawPrefix(std::string_view text)
{
  return std::ranges::find(RAW_PREFIXES, text) != RAW_PREFIXES.end();
}

bool isStringPrefix(std::string_view text)
{
  return std::ranges::find(STRING_PREFIXES, text) != STRING_PREFIXES.end();
}

bool isLiteralPrefix(std::string_view text, char quote)
{
  if (quote == '"') {
    return isRawPrefix(text) || isStringPrefix(text);
  }
  return isStringPrefix(text);
}

std::vector<std::size_t> lineStartsOf(std::string_view text)
{
  auto starts = std::vector<std::size_t>{0};
  for (auto index = std::size_t{0}; index < text.size(); ++index) {
    if (text[index] == '\n') {
      starts.push_back(index + 1);
    }
  }
  return starts;
}

tl::unexpected<Error> failAtLine(const ErrorDefinition& definition,
                                 std::size_t line)
{
  return fail(definition, std::to_string(line));
}

class Scanner
{
public:
  explicit Scanner(std::string_view text)
      : text_{text}, lineStarts_{lineStartsOf(text)}
  {
  }

  Result<ScannedSource> run()
  {
    while (position_ < text_.size()) {
      if (atSplice(position_)) {
        code_ += "\\\n";
        position_ = spliceEnd(position_);
      } else if (const auto stepped = step(); !stepped) {
        return tl::unexpected<Error>{stepped.error()};
      }
    }
    flushPending();
    return ScannedSource{.code = code_, .comments = comments_};
  }

private:
  bool atSplice(std::size_t position) const
  {
    if (position >= text_.size() || text_[position] != '\\') {
      return false;
    }
    return charAt(position + 1) == '\n' ||
           (charAt(position + 1) == '\r' && charAt(position + 2) == '\n');
  }

  std::size_t spliceEnd(std::size_t position) const
  {
    return charAt(position + 1) == '\n' ? position + 2 : position + 3;
  }

  std::size_t logicalFrom(std::size_t position) const
  {
    while (atSplice(position)) {
      position = spliceEnd(position);
    }
    return position;
  }

  char charAt(std::size_t position) const
  {
    return position < text_.size() ? text_[position] : '\0';
  }

  std::size_t lineOf(std::size_t offset) const
  {
    return static_cast<std::size_t>(
        std::ranges::upper_bound(lineStarts_, offset) - lineStarts_.begin());
  }

  std::size_t countSplices(std::size_t from, std::size_t to) const
  {
    auto count = std::size_t{0};
    auto cursor = from;
    while (cursor < to) {
      if (atSplice(cursor)) {
        ++count;
        cursor = spliceEnd(cursor);
      } else {
        ++cursor;
      }
    }
    return count;
  }

  void moveTo(std::size_t index)
  {
    pendingSplices_ += countSplices(position_, index);
    position_ = index;
  }

  char takeAt(std::size_t index)
  {
    moveTo(index);
    const auto value = text_[position_];
    ++position_;
    return value;
  }

  void flushPending()
  {
    for (; pendingSplices_ > 0; --pendingSplices_) {
      code_ += "\\\n";
    }
  }

  void noteToken(std::string_view text)
  {
    const auto startsLine = !lineHasToken_;
    lineHasToken_ = true;
    if (startsLine && text == "#") {
      directive_ = Directive::hash;
    } else if (directive_ == Directive::hash && text == "include") {
      directive_ = Directive::include;
    } else {
      directive_ = Directive::none;
    }
  }

  void emitToken(std::string_view text)
  {
    code_ += text;
    noteToken(text);
    flushPending();
  }

  void emitPlaceholder(char quote)
  {
    flushPending();
    code_ += quote;
    code_ += quote;
    noteToken(EMPTY_LITERAL_MARK);
  }

  Result<void> step()
  {
    const auto current = text_[position_];
    if (current == '\n') {
      code_ += '\n';
      ++position_;
      lineHasToken_ = false;
      directive_ = Directive::none;
      return {};
    }
    if (isSpace(current)) {
      code_ += ' ';
      ++position_;
      return {};
    }
    const auto next = charAt(logicalFrom(position_ + 1));
    if (current == '/' && next == '/') {
      return readLineComment();
    }
    if (current == '/' && next == '*') {
      return readBlockComment();
    }
    if (isIdentifierStart(current)) {
      return readWord();
    }
    if (isDigit(current) || (current == '.' && isDigit(next))) {
      readNumber();
      return {};
    }
    if (directive_ == Directive::include && (current == '<' || current == '"')) {
      readHeaderName();
      return {};
    }
    if (current == '"' || current == '\'') {
      return readQuoted(current, false);
    }
    ++position_;
    emitToken(std::string{current});
    return {};
  }

  Result<void> readLineComment()
  {
    const auto start = position_;
    code_ += ' ';
    while (true) {
      const auto index = logicalFrom(position_);
      if (index >= text_.size() || text_[index] == '\n') {
        break;
      }
      takeAt(index);
    }
    comments_.push_back(Comment{.line = lineOf(start),
                                .endLine = lineOf(position_ - 1)});
    return {};
  }

  Result<void> readBlockComment()
  {
    const auto start = position_;
    code_ += ' ';
    takeAt(logicalFrom(position_));
    takeAt(logicalFrom(position_));
    while (true) {
      const auto index = logicalFrom(position_);
      if (index >= text_.size()) {
        return failAtLine(gate_errors::UNTERMINATED_COMMENT, lineOf(start));
      }
      if (text_[index] == '*' && charAt(logicalFrom(index + 1)) == '/') {
        takeAt(index);
        takeAt(logicalFrom(position_));
        break;
      }
      if (text_[index] == '\n') {
        code_ += '\n';
      }
      takeAt(index);
    }
    comments_.push_back(Comment{.line = lineOf(start),
                                .endLine = lineOf(position_ - 1)});
    return {};
  }

  Result<void> readWord()
  {
    auto text = std::string{};
    while (true) {
      const auto index = logicalFrom(position_);
      if (index >= text_.size() || !isIdentifierPart(text_[index])) {
        break;
      }
      text += takeAt(index);
    }
    const auto quote = logicalFrom(position_);
    const auto mark = charAt(quote);
    emitToken(text);
    if (quote < text_.size() && (mark == '"' || mark == '\'') &&
        isLiteralPrefix(text, mark)) {
      return readQuoted(mark, mark == '"' && isRawPrefix(text));
    }
    return {};
  }

  void readNumber()
  {
    auto text = std::string{};
    text += takeAt(logicalFrom(position_));
    while (true) {
      const auto index = logicalFrom(position_);
      if (index >= text_.size()) {
        break;
      }
      const auto value = text_[index];
      const auto separated = value == '\'' &&
                             isIdentifierPart(charAt(logicalFrom(index + 1)));
      const auto signed_ = (value == '+' || value == '-') &&
                           isExponentMark(text.back());
      if (isIdentifierPart(value) || value == '.' || separated || signed_) {
        text += takeAt(index);
      } else {
        break;
      }
    }
    emitToken(text);
  }

  void readHeaderName()
  {
    flushPending();
    const auto close = text_[position_] == '<' ? '>' : '"';
    code_ += text_[position_];
    ++position_;
    while (position_ < text_.size() && text_[position_] != close &&
           text_[position_] != '\n') {
      code_ += text_[position_];
      ++position_;
    }
    if (position_ < text_.size() && text_[position_] == close) {
      code_ += close;
      ++position_;
    }
    noteToken(HEADER_NAME_MARK);
  }

  Result<void> readQuoted(char quote, bool raw)
  {
    const auto open = logicalFrom(position_);
    moveTo(open);
    if (raw) {
      return readRaw(open);
    }
    emitPlaceholder(quote);
    takeAt(open);
    while (true) {
      const auto index = logicalFrom(position_);
      if (index >= text_.size() || text_[index] == '\n') {
        return failAtLine(gate_errors::UNTERMINATED_LITERAL, lineOf(open));
      }
      const auto value = takeAt(index);
      if (value == quote) {
        flushPending();
        return {};
      }
      if (value == '\\') {
        const auto escaped = logicalFrom(position_);
        if (escaped >= text_.size()) {
          return failAtLine(gate_errors::UNTERMINATED_LITERAL, lineOf(open));
        }
        takeAt(escaped);
      }
    }
  }

  Result<void> readRaw(std::size_t open)
  {
    emitPlaceholder('"');
    auto cursor = open + 1;
    auto delimiter = std::string{};
    while (cursor < text_.size() && text_[cursor] != '(') {
      if (!isDelimiterCharacter(text_[cursor]) ||
          delimiter.size() == MAX_DELIMITER_LENGTH) {
        return failAtLine(gate_errors::INVALID_RAW_DELIMITER, lineOf(open));
      }
      delimiter += text_[cursor];
      ++cursor;
    }
    if (cursor >= text_.size()) {
      return failAtLine(gate_errors::INVALID_RAW_DELIMITER, lineOf(open));
    }
    const auto terminator = ")" + delimiter + "\"";
    const auto close = text_.find(terminator, cursor + 1);
    if (close == std::string_view::npos) {
      return failAtLine(gate_errors::UNTERMINATED_LITERAL, lineOf(open));
    }
    const auto end = close + terminator.size();
    for (auto index = open; index < end; ++index) {
      if (text_[index] == '\n') {
        code_ += '\n';
      }
    }
    position_ = end;
    return {};
  }

  std::string_view text_;
  std::vector<std::size_t> lineStarts_;
  std::size_t position_ = 0;
  std::size_t pendingSplices_ = 0;
  bool lineHasToken_ = false;
  Directive directive_ = Directive::none;
  std::string code_;
  std::vector<Comment> comments_;
};
}

Result<ScannedSource> scanSource(std::string_view text)
{
  return Scanner{text}.run();
}

std::vector<Token> tokenize(std::string_view code)
{
  auto tokens = std::vector<Token>{};
  auto line = std::size_t{1};
  auto cursor = std::size_t{0};
  while (cursor < code.size()) {
    const auto current = code[cursor];
    const auto next = cursor + 1 < code.size() ? code[cursor + 1] : '\0';
    if (current == '\n') {
      tokens.push_back(Token{.kind = TokenKind::endOfLine,
                             .text = "\n",
                             .line = line});
      ++line;
      ++cursor;
    } else if (current == '\\' && next == '\n') {
      ++line;
      cursor += 2;
    } else if (isSpace(current)) {
      ++cursor;
    } else if (isIdentifierStart(current)) {
      auto end = cursor + 1;
      while (end < code.size() && isIdentifierPart(code[end])) {
        ++end;
      }
      tokens.push_back(Token{.kind = TokenKind::identifier,
                             .text = std::string{code.substr(cursor, end - cursor)},
                             .line = line});
      cursor = end;
    } else if (isDigit(current) || (current == '.' && isDigit(next))) {
      auto end = cursor + 1;
      while (end < code.size() &&
             (isIdentifierPart(code[end]) || code[end] == '.' ||
              (code[end] == '\'' && end + 1 < code.size() &&
               isIdentifierPart(code[end + 1])) ||
              ((code[end] == '+' || code[end] == '-') &&
               isExponentMark(code[end - 1])))) {
        ++end;
      }
      tokens.push_back(Token{.kind = TokenKind::number,
                             .text = std::string{code.substr(cursor, end - cursor)},
                             .line = line});
      cursor = end;
    } else if (current == '"' || current == '\'') {
      auto end = cursor + 1;
      while (end < code.size() && code[end] != current && code[end] != '\n') {
        ++end;
      }
      if (end < code.size() && code[end] == current) {
        ++end;
      }
      tokens.push_back(Token{.kind = TokenKind::literal,
                             .text = std::string{code.substr(cursor, end - cursor)},
                             .line = line});
      cursor = end;
    } else {
      tokens.push_back(Token{.kind = TokenKind::punctuator,
                             .text = std::string{current},
                             .line = line});
      ++cursor;
    }
  }
  return tokens;
}

std::size_t errorLine(const Error& error)
{
  auto line = std::size_t{0};
  const auto& detail = error.detail;
  const auto parsed = std::from_chars(detail.data(), detail.data() + detail.size(), line);
  return parsed.ec == std::errc{} ? line : 0;
}
}
