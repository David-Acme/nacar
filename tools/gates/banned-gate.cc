#include "gates/banned-gate.hxx"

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
constexpr auto BANNED_IDENTIFIERS =
    std::array<std::string_view, 46>{"throw",
                                     "try",
                                     "catch",
                                     "dynamic_cast",
                                     "typeid",
                                     "goto",
                                     "NULL",
                                     "rand",
                                     "srand",
                                     "time_t",
                                     "mktime",
                                     "strftime",
                                     "char8_t",
                                     "printf",
                                     "fprintf",
                                     "sprintf",
                                     "snprintf",
                                     "vprintf",
                                     "vfprintf",
                                     "vsprintf",
                                     "vsnprintf",
                                     "wprintf",
                                     "fwprintf",
                                     "swprintf",
                                     "scanf",
                                     "fscanf",
                                     "sscanf",
                                     "vscanf",
                                     "vfscanf",
                                     "vsscanf",
                                     "setenv",
                                     "unsetenv",
                                     "putenv",
                                     "clearenv",
                                     "_putenv",
                                     "_putenv_s",
                                     "_wputenv",
                                     "_wputenv_s",
                                     "SetEnvironmentVariableA",
                                     "SetEnvironmentVariableW",
                                     "SetEnvironmentVariable",
                                     "SetEnvironmentStrings",
                                     "SetEnvironmentStringsA",
                                     "SetEnvironmentStringsW",
                                     "_tputenv",
                                     "_tputenv_s"};
constexpr auto PLATFORM_MACRO_NAMES =
    std::array<std::string_view, 31>{"OVERFLOW", "UNDERFLOW", "DOMAIN",
                                     "SING",     "TLOSS",     "PLOSS",
                                     "ERROR",    "DELETE",    "IN",
                                     "OUT",      "OPTIONAL",  "NEAR",
                                     "FAR",      "CONST",     "VOID",
                                     "TRUE",     "FALSE",     "INFINITE",
                                     "IGNORE",   "PASCAL",    "CALLBACK",
                                     "WINAPI",   "min",       "max",
                                     "near",     "far",       "small",
                                     "hyper",    "interface", "pascal",
                                     "cdecl"};
constexpr auto QUALIFIED_MACRO_NAMES =
    std::array<std::string_view, 2>{"min", "max"};
constexpr auto TIME_ZONE_DATABASE_NAMES =
    std::array<std::string_view, 7>{"get_tzdb",     "get_tzdb_list",
                                    "reload_tzdb",  "remote_version",
                                    "current_zone", "locate_zone",
                                    "zoned_time"};
constexpr auto UTF16_IDENTIFIERS =
    std::array<std::string_view, 3>{"char16_t", "u16string", "u16string_view"};
constexpr auto STD_BANNED_NAMES =
    std::array<std::string_view, 7>{"bind",  "endl", "regex", "future",
                                    "async", "tm",   "format"};
constexpr auto BANNED_INCLUDES =
    std::array<std::string_view, 2>{"<iostream>", "<format>"};
constexpr auto NODISCARD = std::string_view{"nodiscard"};
constexpr auto RETURN_LIKE =
    std::array<std::string_view, 15>{"return",   "co_return", "co_yield",
                                     "co_await", "throw",     "case",
                                     "else",     "do",        "not",
                                     "and",      "or",        "delete",
                                     "new",      "sizeof",    "typedef"};
constexpr auto EXPRESSION_KEYWORDS =
    std::array<std::string_view, 11>{"return",   "co_return", "co_yield",
                                     "co_await", "throw",     "case",
                                     "else",     "do",        "not",
                                     "and",      "or"};
constexpr auto BUILTIN_TYPES =
    std::array<std::string_view, 14>{"bool",     "char",    "char32_t",
                                     "double",   "float",   "int",
                                     "long",     "short",   "signed",
                                     "unsigned", "void",    "wchar_t",
                                     "const",    "volatile"};
constexpr auto NON_CAST_FOLLOWERS =
    std::array<std::string_view, 10>{"const",    "volatile", "noexcept",
                                     "mutable",  "override", "final",
                                     "requires", "throw",    "if",
                                     "else"};
constexpr auto FOLLOWING_PUNCTUATORS =
    std::array<std::string_view, 7>{"(", "*", "&", "+", "-", "!", "~"};
constexpr auto FORBIDDEN_LOCALTIME = std::string_view{"localtime"};
constexpr auto FORBIDDEN_GMTIME = std::string_view{"gmtime"};
constexpr auto NACAR_PREFIX = std::string_view{"NACAR_"};
constexpr auto SYSTEM_CLOCK_FILE =
    std::string_view{"src/base/time/system-clock.cc"};
constexpr auto COMPILER_BUILTIN_PREFIX = std::string_view{"__builtin_"};
constexpr auto OVERFLOW_ALTERNATIVE =
    std::string_view{"std::numeric_limits checks before the operation"};
constexpr auto DEFAULT_BUILTIN_ALTERNATIVE =
    std::string_view{"a standard C++ alternative"};

struct BuiltinAlternative
{
  std::string_view prefix;
  std::string_view replacement;
};

constexpr auto COMPILER_BUILTIN_ALTERNATIVES = std::to_array<
    BuiltinAlternative>(
    {{.prefix = "__builtin_bit_cast", .replacement = "std::bit_cast"},
     {.prefix = "__builtin_popcount",
      .replacement = "std::popcount from <bit>"},
     {.prefix = "__builtin_clz", .replacement = "std::countl_zero from <bit>"},
     {.prefix = "__builtin_ctz", .replacement = "std::countr_zero from <bit>"},
     {.prefix = "__builtin_add_overflow", .replacement = OVERFLOW_ALTERNATIVE},
     {.prefix = "__builtin_sub_overflow", .replacement = OVERFLOW_ALTERNATIVE},
     {.prefix = "__builtin_mul_overflow", .replacement = OVERFLOW_ALTERNATIVE},
     {.prefix = "__builtin_expect",
      .replacement = "[[likely]] or [[unlikely]]"}});

bool contains(const auto& names, std::string_view text)
{
  return std::ranges::find(names, text) != names.end();
}

bool isBuiltinType(std::string_view text)
{
  return contains(BUILTIN_TYPES, text);
}

std::string builtinMessage(std::string_view identifier)
{
  auto replacement = DEFAULT_BUILTIN_ALTERNATIVE;
  for (const auto& entry : COMPILER_BUILTIN_ALTERNATIVES) {
    if (startsWith(identifier, entry.prefix)) {
      replacement = entry.replacement;
      break;
    }
  }
  return std::string{identifier} +
         " is a compiler builtin that does not exist in MSVC; use " +
         std::string{replacement};
}

std::vector<Violation> builtinViolations(std::string_view path,
                                         const std::vector<Token>& tokens)
{
  auto violations = std::vector<Violation>{};
  for (const auto& token : tokens) {
    if (token.kind == TokenKind::identifier &&
        startsWith(token.text, COMPILER_BUILTIN_PREFIX)) {
      violations.push_back(Violation{.path = std::string{path},
                                     .line = token.line,
                                     .message = builtinMessage(token.text)});
    }
  }
  return violations;
}

struct DirectiveSpan
{
  std::size_t index;
  std::size_t end;
  std::string_view name;
};

class BannedChecker
{
public:
  BannedChecker(std::string_view path, std::vector<Token> tokens)
      : path_{path}, tokens_{std::move(tokens)}
  {
  }

  std::vector<Violation> run()
  {
    for (auto index = std::size_t{0}; index < tokens_.size(); ++index) {
      if (startsDirective(index)) {
        checkDirective(index);
        if (isIncludeDirective(index)) {
          index = lineEnd(index);
          continue;
        }
      }
      checkToken(index);
    }
    closeConditionals();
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

  bool isIdentifier(std::size_t index, std::string_view text) const
  {
    return index < tokens_.size() &&
           tokens_[index].kind == TokenKind::identifier &&
           tokens_[index].text == text;
  }

  bool isScopeQualified(std::size_t index) const
  {
    return index >= 2 && isPunctuator(index - 1, ":") &&
           isPunctuator(index - 2, ":");
  }

  bool startsDirective(std::size_t index) const
  {
    if (!isPunctuator(index, "#")) {
      return false;
    }
    return index == 0 || tokens_[index - 1].kind == TokenKind::endOfLine;
  }

  bool isIncludeDirective(std::size_t index) const
  {
    return isIdentifier(index + 1, "include");
  }

  std::size_t lineEnd(std::size_t index) const
  {
    auto end = index;
    while (end < tokens_.size() && tokens_[end].kind != TokenKind::endOfLine) {
      ++end;
    }
    return end;
  }

  std::size_t lineAt(std::size_t index) const { return tokens_[index].line; }

  void report(std::size_t index, std::string message)
  {
    violations_.push_back(Violation{.path = std::string{path_},
                                    .line = lineAt(index),
                                    .message = std::move(message)});
  }

  bool isCFile() const { return endsWith(path_, ".c"); }
  bool isUtf16Source() const
  {
    return endsWith(path_, "-windows.cc") || endsWith(path_, "-icu.cc");
  }

  bool isNacarHeader() const { return path_ == "include/nacar/nacar.h"; }

  bool allowedCondition(std::string_view name) const
  {
    return startsWith(name, NACAR_PREFIX) ||
           (isNacarHeader() && (name == "__cplusplus" || name == "_WIN32"));
  }

  void checkToken(std::size_t index)
  {
    const auto& token = tokens_[index];
    if (token.kind == TokenKind::punctuator && token.text == "[" &&
        !isCFile()) {
      checkCArray(index);
    }
    if (token.kind == TokenKind::punctuator && token.text == "(" &&
        !isCFile()) {
      checkCast(index);
    }
    if (token.kind != TokenKind::identifier) {
      return;
    }
    const auto text = std::string_view{token.text};
    if (contains(BANNED_IDENTIFIERS, text)) {
      report(index, std::string{text} + " is not allowed");
    }
    if (startsWith(text, COMPILER_BUILTIN_PREFIX)) {
      report(index, builtinMessage(text));
    }
    if (contains(PLATFORM_MACRO_NAMES, text) &&
        !(contains(QUALIFIED_MACRO_NAMES, text) && isScopeQualified(index))) {
      report(index, std::string{text} + " is a macro on a supported platform");
    }
    if (startsWith(text, FORBIDDEN_LOCALTIME) ||
        startsWith(text, FORBIDDEN_GMTIME)) {
      report(index,
             std::string{text} + " is not allowed; use nacar::base time");
    }
    checkNewDelete(index);
    if (text == "typedef" && !isCFile()) {
      report(index, "typedef is not allowed; use using");
    }
    checkLiteralPrefix(index);
    if (contains(UTF16_IDENTIFIERS, text) && !isUtf16Source()) {
      report(index,
             std::string{text} + " is only allowed in Windows and ICU sources");
    }
    checkTestsOnly(index);
    checkSystemClock(index);
    checkStdName(index);
    checkTimeZoneDatabase(index);
    checkDetach(index);
    checkNodiscard(index);
    if (text == "tm" && isIdentifier(index - 1, "struct")) {
      report(index, "struct tm is not allowed; use nacar::base time");
    }
  }

  void checkNewDelete(std::size_t index)
  {
    const auto text = textAt(index);
    const auto operatorBefore =
        index > 0 && isIdentifier(index - 1, "operator");
    if (text == "new" && !operatorBefore) {
      report(index, "new is not allowed; use std::unique_ptr or handles");
    }
    if (text == "delete" && !operatorBefore &&
        (index == 0 || !isPunctuator(index - 1, "="))) {
      report(index, "delete is not allowed; use std::unique_ptr or handles");
    }
  }

  void checkLiteralPrefix(std::size_t index)
  {
    const auto text = textAt(index);
    const auto literalNext = index + 1 < tokens_.size() &&
                             tokens_[index + 1].kind == TokenKind::literal;
    if (!literalNext) {
      return;
    }
    if ((text == "u8" || text == "u8R") && startsWith(path_, "include/")) {
      report(index, "u8 literals are not allowed in the public API");
    }
    if ((text == "u" || text == "uR") && !isUtf16Source()) {
      report(index,
             "UTF-16 literals are only allowed in Windows and ICU sources");
    }
  }

  void checkTestsOnly(std::size_t index)
  {
    const auto text = textAt(index);
    if (startsWith(path_, "tests/") &&
        (text == "sleep_for" || text == "sleep_until")) {
      report(index, std::string{text} + " is not allowed in tests");
    }
  }

  void checkSystemClock(std::size_t index)
  {
    if (textAt(index) != "system_clock" || !isPunctuator(index + 1, ":") ||
        !isPunctuator(index + 2, ":") || !isIdentifier(index + 3, "now")) {
      return;
    }
    if (path_ != SYSTEM_CLOCK_FILE) {
      report(index, "system_clock::now is only allowed in SystemClock");
    }
  }

  void checkStdName(std::size_t index)
  {
    if (textAt(index) != "std" || !isPunctuator(index + 1, ":") ||
        !isPunctuator(index + 2, ":") || index + 3 >= tokens_.size()) {
      return;
    }
    const auto name = textAt(index + 3);
    if (contains(STD_BANNED_NAMES, name)) {
      report(index, "std::" + std::string{name} + " is not allowed");
    }
  }

  void checkDetach(std::size_t index)
  {
    if (textAt(index) != "detach" || !isPunctuator(index + 1, "(")) {
      return;
    }
    const auto member =
        isPunctuator(index - 1, ".") ||
        (isPunctuator(index - 1, ">") && isPunctuator(index - 2, "-"));
    if (member) {
      report(index, "detach() is not allowed; use std::jthread or TaskScope");
    }
  }

  bool typeKeywordBefore(std::size_t open) const
  {
    auto cursor = open;
    while (cursor > 0) {
      --cursor;
      if (tokens_[cursor].kind != TokenKind::endOfLine) {
        return isIdentifier(cursor, "class") || isIdentifier(cursor, "struct");
      }
    }
    return false;
  }

  void checkNodiscard(std::size_t index)
  {
    if (textAt(index) != NODISCARD || !isPunctuator(index - 1, "[") ||
        !isPunctuator(index - 2, "[")) {
      return;
    }
    const auto typeDeclaration =
        typeKeywordBefore(index - 2) && isPunctuator(index + 1, "]");
    if (!typeDeclaration) {
      report(index, "[[nodiscard]] is only allowed on a class, struct or enum "
                    "class declaration");
    }
  }

  void checkTimeZoneDatabase(std::size_t index)
  {
    const auto text = textAt(index);
    if (startsWith(path_, "src/") && contains(TIME_ZONE_DATABASE_NAMES, text)) {
      report(index, std::string{text} +
                        " is not allowed in src; time zones come from the "
                        "TZif engine");
    }
  }

  void checkCArray(std::size_t index)
  {
    if (index == 0 || tokens_[index - 1].kind != TokenKind::identifier) {
      return;
    }
    const auto name = tokens_[index - 1].text;
    if (contains(RETURN_LIKE, name) || name == "operator" || name == "auto" ||
        name == "class" || name == "struct") {
      return;
    }
    if (isBuiltinType(name)) {
      report(index, "C arrays are not allowed; use std::array");
      return;
    }
    if (index < 2 || tokens_[index - 2].kind != TokenKind::identifier ||
        contains(RETURN_LIKE, tokens_[index - 2].text)) {
      return;
    }
    report(index, "C arrays are not allowed; use std::array");
  }

  void checkCast(std::size_t index)
  {
    if (index > 0 && tokens_[index - 1].kind == TokenKind::identifier &&
        !contains(EXPRESSION_KEYWORDS, tokens_[index - 1].text)) {
      return;
    }
    auto close = index + 1;
    auto builtin = false;
    while (close < tokens_.size() && !isPunctuator(close, ")")) {
      const auto& token = tokens_[close];
      if (token.kind == TokenKind::identifier) {
        builtin = builtin || isBuiltinType(token.text);
      }
      else if (token.kind != TokenKind::punctuator ||
               (token.text != ":" && token.text != "*" && token.text != "&")) {
        return;
      }
      ++close;
    }
    if (close >= tokens_.size() || close == index + 1 ||
        close + 1 >= tokens_.size()) {
      return;
    }
    const auto next = close + 1;
    const auto& follower = tokens_[next];
    const auto typeFollower = follower.kind == TokenKind::identifier
                                  ? !contains(NON_CAST_FOLLOWERS, follower.text)
                                  : follower.kind == TokenKind::number ||
                                        follower.kind == TokenKind::literal;
    const auto unaryFollower = builtin &&
                               follower.kind == TokenKind::punctuator &&
                               contains(FOLLOWING_PUNCTUATORS, follower.text) &&
                               !isPunctuator(next + 1, ">");
    if (typeFollower || unaryFollower) {
      report(index, "C-style casts are not allowed; use static_cast");
    }
  }

  void checkDirective(std::size_t index)
  {
    const auto end = lineEnd(index);
    if (index + 1 >= end) {
      return;
    }
    if (tokens_[index + 1].kind != TokenKind::identifier) {
      report(index, "preprocessor directive not allowed");
      return;
    }
    const auto name = tokens_[index + 1].text;
    if (name == "include") {
      checkInclude(index, end);
    }
    else if (name == "pragma") {
      if (index + 2 >= end || tokens_[index + 2].text != "once") {
        report(index, "only #pragma once is allowed");
      }
    }
    else if (name == "define" || name == "undef") {
      checkMacroName(index, end);
    }
    else if (name == "if" || name == "ifdef" || name == "ifndef" ||
             name == "elif") {
      checkConditional(DirectiveSpan{.index = index, .end = end, .name = name});
    }
    else if (name == "else" || name == "endif") {
      checkBranchEnd(index, name);
    }
    else {
      report(index, "preprocessor directive not allowed");
    }
  }

  void checkInclude(std::size_t index, std::size_t end)
  {
    auto header = std::string{};
    for (auto cursor = index + 2; cursor < end; ++cursor) {
      header += tokens_[cursor].text;
    }
    if (contains(BANNED_INCLUDES, header)) {
      report(index, header + " is not allowed");
    }
  }

  void checkMacroName(std::size_t index, std::size_t end)
  {
    if (index + 2 >= end || tokens_[index + 2].kind != TokenKind::identifier ||
        !startsWith(tokens_[index + 2].text, NACAR_PREFIX)) {
      report(index, "macros are not allowed except NACAR_ names");
    }
  }

  bool conditionAllowed(DirectiveSpan span)
  {
    if (span.name == "ifdef" || span.name == "ifndef") {
      return span.index + 2 < span.end &&
             tokens_[span.index + 2].kind == TokenKind::identifier &&
             allowedCondition(tokens_[span.index + 2].text);
    }
    auto identifiers = std::size_t{0};
    for (auto cursor = span.index + 2; cursor < span.end; ++cursor) {
      if (tokens_[cursor].kind != TokenKind::identifier ||
          tokens_[cursor].text == "defined") {
        continue;
      }
      ++identifiers;
      if (!allowedCondition(tokens_[cursor].text)) {
        return false;
      }
    }
    return identifiers > 0;
  }

  void checkConditional(DirectiveSpan span)
  {
    const auto allowed = conditionAllowed(span);
    if (span.name == "elif") {
      if (conditionals_.empty()) {
        report(span.index, "#elif without #if");
      }
      else if (!allowed) {
        report(span.index, "conditionals are only allowed on NACAR_ macros");
      }
      return;
    }
    conditionals_.push_back(
        Conditional{.allowed = allowed, .index = span.index});
    if (!allowed) {
      report(span.index, "conditionals are only allowed on NACAR_ macros");
    }
  }

  void checkBranchEnd(std::size_t index, std::string_view name)
  {
    if (conditionals_.empty()) {
      report(index, "#" + std::string{name} + " without #if");
      return;
    }
    if (name == "endif") {
      conditionals_.pop_back();
    }
  }

  void closeConditionals()
  {
    for (const auto& conditional : conditionals_) {
      if (conditional.allowed) {
        report(conditional.index, "conditional without #endif");
      }
    }
  }

  struct Conditional
  {
    bool allowed = false;
    std::size_t index = 0;
  };

  std::string_view path_;
  std::vector<Token> tokens_;
  std::vector<Violation> violations_;
  std::vector<Conditional> conditionals_;
};
}

std::vector<Violation> checkBanned(std::string_view path, std::string_view text)
{
  if (!isCppPath(path)) {
    return {};
  }
  auto scanned = scanSource(text);
  if (!scanned) {
    return {
        Violation{.path = std::string{path},
                  .line = errorLine(scanned.error()),
                  .message = std::string{scanned.error().definition->message}}};
  }
  auto tokens = tokenize(scanned->code);
  if (endsWith(path, ".in")) {
    return builtinViolations(path, tokens);
  }
  return BannedChecker{path, std::move(tokens)}.run();
}
}
