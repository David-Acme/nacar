#include "gates/log-content-gate.hxx"

#include "gates/source-files.hxx"
#include "gates/source-scanner.hxx"
#include "gates/violation.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto LOG_NAMESPACE = std::string_view{"log"};
constexpr auto LOG_CALLS =
    std::array<std::string_view, 3>{"info", "warn", "error"};
constexpr auto CONTENT_NAMES =
    std::array<std::string_view, 16>{"text",      "userText", "content",
                                     "arguments", "answer",   "input",
                                     "query",     "body",     "value",
                                     "password",  "secret",   "token",
                                     "email",     "phone",    "address",
                                     "clipboard"};
constexpr auto EXPRESSION_KEYWORDS =
    std::array<std::string_view, 11>{"return",   "co_return", "co_yield",
                                     "co_await", "throw",     "case",
                                     "else",     "do",        "not",
                                     "and",      "or"};
constexpr auto SUBSTR_MEMBER = std::string_view{"substr"};
constexpr auto CONTENT_ADVICE =
    std::string_view{"; content is logged at debug or dropped"};

bool contains(const auto& names, std::string_view text)
{
  return std::ranges::find(names, text) != names.end();
}

std::string joinNames(const std::vector<std::string_view>& names)
{
  auto joined = std::string{};
  for (const auto name : names) {
    if (!joined.empty()) {
      joined += ", ";
    }
    joined += name;
  }
  return joined;
}

class LogContentChecker
{
public:
  LogContentChecker(std::string_view path, std::vector<Token> tokens)
      : path_{path}, tokens_{std::move(tokens)}
  {
  }

  std::vector<Violation> run()
  {
    collectScopes();
    for (auto index = std::size_t{0}; index < tokens_.size(); ++index) {
      if (isLogCall(index)) {
        checkCall(index);
      }
    }
    return violations_;
  }

private:
  std::string_view textAt(std::size_t index) const
  {
    return tokens_[index].text;
  }

  bool isPunctuator(std::size_t index, std::string_view text) const
  {
    return index < tokens_.size() &&
           tokens_[index].kind == TokenKind::punctuator &&
           tokens_[index].text == text;
  }

  bool isIdentifier(std::size_t index) const
  {
    return index < tokens_.size() &&
           tokens_[index].kind == TokenKind::identifier;
  }

  bool isIdentifier(std::size_t index, std::string_view text) const
  {
    return isIdentifier(index) && tokens_[index].text == text;
  }

  bool isAlias(std::string_view name) const
  {
    return name == LOG_NAMESPACE || contains(aliases_, name);
  }

  bool isLogName(std::size_t index) const
  {
    return isIdentifier(index) && contains(LOG_CALLS, textAt(index));
  }

  std::size_t statementEnd(std::size_t from) const
  {
    auto cursor = from;
    while (cursor < tokens_.size() && !isPunctuator(cursor, ";")) {
      ++cursor;
    }
    return cursor;
  }

  std::size_t lastIdentifier(std::size_t from, std::size_t to) const
  {
    for (auto cursor = to; cursor > from; --cursor) {
      if (isIdentifier(cursor - 1)) {
        return cursor - 1;
      }
    }
    return tokens_.size();
  }

  std::size_t qualifierBefore(std::size_t index) const
  {
    if (index >= 3 && isPunctuator(index - 1, ":") &&
        isPunctuator(index - 2, ":") && isIdentifier(index - 3)) {
      return index - 3;
    }
    return tokens_.size();
  }

  std::size_t chainStart(std::size_t index) const
  {
    auto start = index;
    while (qualifierBefore(start) < tokens_.size()) {
      start = qualifierBefore(start);
    }
    return start;
  }

  bool isMemberAccess(std::size_t start) const
  {
    return (start >= 1 && isPunctuator(start - 1, ".")) ||
           (start >= 2 && isPunctuator(start - 1, ">") &&
            isPunctuator(start - 2, "-"));
  }

  bool startsOperand(std::size_t start) const
  {
    return start == 0 || !isIdentifier(start - 1) ||
           contains(EXPRESSION_KEYWORDS, textAt(start - 1));
  }

  bool isGlobalQualified(std::size_t index) const
  {
    return index >= 2 && isPunctuator(index - 1, ":") &&
           isPunctuator(index - 2, ":");
  }

  void collectScopes()
  {
    for (auto index = std::size_t{0}; index < tokens_.size(); ++index) {
      if (isIdentifier(index, "namespace")) {
        collectNamespace(index);
      }
      else if (isIdentifier(index, "using")) {
        collectUsing(index);
      }
    }
  }

  void collectNamespace(std::size_t index)
  {
    if (isIdentifier(index + 1) && isPunctuator(index + 2, "=")) {
      const auto last = lastIdentifier(index + 3, statementEnd(index + 3));
      if (last < tokens_.size() && isAlias(textAt(last))) {
        aliases_.push_back(textAt(index + 1));
      }
      return;
    }
    auto end = index + 1;
    while (isIdentifier(end) || isPunctuator(end, ":")) {
      ++end;
    }
    if (isPunctuator(end, "{") && isIdentifier(end - 1, LOG_NAMESPACE)) {
      importLogCalls();
    }
  }

  void collectUsing(std::size_t index)
  {
    const auto end = statementEnd(index + 1);
    if (isIdentifier(index + 1, "namespace")) {
      const auto last = lastIdentifier(index + 2, end);
      if (last < tokens_.size() && isAlias(textAt(last))) {
        importLogCalls();
      }
      return;
    }
    for (auto cursor = index + 1; cursor < end; ++cursor) {
      const auto qualifier = qualifierBefore(cursor);
      if (isLogName(cursor) && qualifier < tokens_.size() &&
          isAlias(textAt(qualifier))) {
        bareNames_.push_back(textAt(cursor));
      }
    }
  }

  void importLogCalls()
  {
    bareNames_.insert(bareNames_.end(), LOG_CALLS.begin(), LOG_CALLS.end());
  }

  bool isLogCall(std::size_t index) const
  {
    if (!isLogName(index) || !isPunctuator(index + 1, "(")) {
      return false;
    }
    const auto start = chainStart(index);
    if (isMemberAccess(start) || !startsOperand(start)) {
      return false;
    }
    const auto qualifier = qualifierBefore(index);
    if (qualifier < tokens_.size()) {
      return isAlias(textAt(qualifier));
    }
    return !isGlobalQualified(index) && contains(bareNames_, textAt(index));
  }

  bool isContentUse(std::size_t index) const
  {
    if (!isIdentifier(index) || !contains(CONTENT_NAMES, textAt(index)) ||
        isPunctuator(index + 1, "(")) {
      return false;
    }
    if (isPunctuator(index + 1, ".")) {
      return isIdentifier(index + 2, SUBSTR_MEMBER);
    }
    return !(isPunctuator(index + 1, "-") && isPunctuator(index + 2, ">"));
  }

  void checkCall(std::size_t index)
  {
    auto names = std::vector<std::string_view>{};
    auto depth = std::size_t{1};
    for (auto cursor = index + 2; cursor < tokens_.size(); ++cursor) {
      if (isPunctuator(cursor, "(")) {
        ++depth;
      }
      else if (isPunctuator(cursor, ")")) {
        --depth;
        if (depth == 0) {
          break;
        }
      }
      else if (isContentUse(cursor)) {
        names.push_back(textAt(cursor));
      }
    }
    if (names.empty()) {
      return;
    }
    std::ranges::sort(names);
    names.erase(std::ranges::unique(names).begin(), names.end());
    violations_.push_back(
        Violation{.path = std::string{path_},
                  .line = tokens_[index].line,
                  .message = "log::" + std::string{textAt(index)} +
                             " streams user content named " + joinNames(names) +
                             std::string{CONTENT_ADVICE}});
  }

  std::string_view path_;
  std::vector<Token> tokens_;
  std::vector<std::string_view> aliases_;
  std::vector<std::string_view> bareNames_;
  std::vector<Violation> violations_;
};
}

std::vector<Violation> checkLogContent(std::string_view path,
                                       std::string_view text)
{
  if (!isCppPath(path)) {
    return {};
  }
  const auto scanned = scanSource(text);
  if (!scanned) {
    return {};
  }
  auto tokens = tokenize(scanned->code);
  std::erase_if(tokens, [](const Token& token) {
    return token.kind == TokenKind::endOfLine;
  });
  return LogContentChecker{path, std::move(tokens)}.run();
}
}
