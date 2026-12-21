#include "gates/includes-gate.hxx"

#include "gates/file-tree.hxx"
#include "gates/source-files.hxx"
#include "gates/source-scanner.hxx"
#include "gates/violation.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <unordered_set>
#include <utility>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto PUBLIC_GENERATED_HEADER =
    std::string_view{"nacar/base/log/log-config.hxx"};
constexpr auto EMBEDDED_RUNTIME_HEADER = std::string_view{"embedded-file.hxx"};
constexpr auto PUBLIC_PREFIX = std::string_view{"nacar/"};
constexpr auto INCLUDE_PREFIX = std::string_view{"include/"};
constexpr auto TESTS_PREFIX = std::string_view{"tests/"};
constexpr auto SRC_ROOT = std::string_view{"src/"};
constexpr auto TOOLS_ROOT = std::string_view{"tools/"};
constexpr auto SUPPORT_ROOT = std::string_view{"tests/support/"};
constexpr auto PRIVATE_ROOTS =
    std::array<std::string_view, 3>{SRC_ROOT, TOOLS_ROOT, SUPPORT_ROOT};
constexpr auto INCLUDE_NEXT = std::string_view{"include_next"};
constexpr auto EMBED_COMMAND = std::string_view{"nacar_embed_files"};
constexpr auto COMPILE_COMMAND = std::string_view{"nacar_compile_nac"};
constexpr auto FILE_COMMAND = std::string_view{"file"};
constexpr auto CONFIGURE_WORD = std::string_view{"configure"};
constexpr auto OUTPUT_WORD = std::string_view{"output"};
constexpr auto NAME_WORD = std::string_view{"NAME"};
constexpr auto HEADER_SUFFIX = std::string_view{".hxx"};
constexpr auto CMAKE_FILE_NAME = std::string_view{"CMakeLists.txt"};
constexpr auto CMAKE_SUFFIX = std::string_view{".cmake"};

struct IncludeNames
{
  std::unordered_set<std::string> files;
  std::unordered_set<std::string> generated;
};

struct IncludeContext
{
  std::string_view path;
  std::vector<Token> tokens;
  const IncludeNames& names;
};

bool isIdentifierChar(char c)
{
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '_';
}

bool isSpace(char c)
{
  return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

bool isIdentifier(std::string_view word)
{
  return !word.empty() && (word.front() < '0' || word.front() > '9') &&
         std::ranges::all_of(word, isIdentifierChar);
}

std::string lowerCase(std::string_view text)
{
  auto lowered = std::string{text};
  for (auto& c : lowered) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  return lowered;
}

bool equalsIgnoreCase(std::string_view word, std::string_view text)
{
  return lowerCase(word) == lowerCase(text);
}

bool hasParentSegment(std::string_view target)
{
  return target == ".." || target.starts_with("../") ||
         target.ends_with("/..") ||
         target.find("/../") != std::string_view::npos;
}

bool isCMakePath(std::string_view path)
{
  const auto slash = path.find_last_of('/');
  const auto name =
      slash == std::string_view::npos ? path : path.substr(slash + 1);
  return name == CMAKE_FILE_NAME || endsWith(path, CMAKE_SUFFIX);
}

std::vector<std::string_view> quoteRootsOf(std::string_view path)
{
  if (startsWith(path, SRC_ROOT)) {
    return {SRC_ROOT};
  }
  if (startsWith(path, TOOLS_ROOT)) {
    return {TOOLS_ROOT, SRC_ROOT};
  }
  if (startsWith(path, TESTS_PREFIX)) {
    return {SRC_ROOT, TOOLS_ROOT, SUPPORT_ROOT};
  }
  return {};
}

std::string directoryOf(std::string_view path)
{
  return std::string{path.substr(0, path.find_last_of('/'))};
}

class CMakeCode
{
public:
  explicit CMakeCode(std::string_view text) : code_{text} {}

  std::string strip()
  {
    auto index = std::size_t{0};
    while (index < code_.size()) {
      index = stripAt(index);
    }
    return code_;
  }

private:
  std::size_t stripAt(std::size_t index)
  {
    if (code_[index] == '#') {
      if (bracketLength(index + 1) != 0) {
        return blankTo(index, bracketEnd(index + 1));
      }
      const auto end = code_.find('\n', index);
      return blankTo(index, end == std::string::npos ? code_.size() : end);
    }
    if (code_[index] == '"') {
      return blankTo(index, quotedEnd(index));
    }
    if (bracketLength(index) != 0) {
      return blankTo(index, bracketEnd(index));
    }
    return index + 1;
  }

  std::size_t bracketLength(std::size_t at) const
  {
    if (at >= code_.size() || code_[at] != '[') {
      return 0;
    }
    auto end = at + 1;
    while (end < code_.size() && code_[end] == '=') {
      ++end;
    }
    return end < code_.size() && code_[end] == '[' ? end - at + 1 : 0;
  }

  std::size_t bracketEnd(std::size_t at) const
  {
    const auto length = bracketLength(at);
    const auto closer = "]" + std::string(length - 2, '=') + "]";
    const auto found = code_.find(closer, at + length);
    return found == std::string::npos ? code_.size() : found + closer.size();
  }

  std::size_t quotedEnd(std::size_t at) const
  {
    auto end = at + 1;
    while (end < code_.size() && code_[end] != '"') {
      end += code_[end] == '\\' ? std::size_t{2} : std::size_t{1};
    }
    return std::min(end + 1, code_.size());
  }

  std::size_t blankTo(std::size_t from, std::size_t to)
  {
    for (auto index = from; index < to; ++index) {
      if (code_[index] != '\n') {
        code_[index] = ' ';
      }
    }
    return to;
  }

  std::string code_;
};

std::vector<std::string_view> callArguments(const std::string& code,
                                            std::string_view command)
{
  auto calls = std::vector<std::string_view>{};
  const auto lowered = lowerCase(code);
  for (auto at = lowered.find(command); at != std::string::npos;
       at = lowered.find(command, at + 1)) {
    const auto after = at + command.size();
    if ((at > 0 && isIdentifierChar(code[at - 1])) ||
        (after < code.size() && isIdentifierChar(code[after]))) {
      continue;
    }
    auto open = after;
    while (open < code.size() && isSpace(code[open])) {
      ++open;
    }
    if (open >= code.size() || code[open] != '(') {
      continue;
    }
    auto depth = std::size_t{0};
    auto close = open;
    for (; close < code.size(); ++close) {
      if (code[close] == '(') {
        ++depth;
      }
      else if (code[close] == ')' && --depth == 0) {
        break;
      }
    }
    if (close == code.size()) {
      continue;
    }
    calls.push_back(std::string_view{code}.substr(open + 1, close - open - 1));
  }
  return calls;
}

std::vector<std::string_view> wordsOf(std::string_view text)
{
  auto words = std::vector<std::string_view>{};
  auto start = std::size_t{0};
  for (auto index = std::size_t{0}; index <= text.size(); ++index) {
    if (index == text.size() || isSpace(text[index])) {
      if (index > start) {
        words.push_back(text.substr(start, index - start));
      }
      start = index + 1;
    }
  }
  return words;
}

void addGeneratedHeaders(std::string_view text,
                         std::unordered_set<std::string>& generated)
{
  const auto code = CMakeCode{text}.strip();
  for (const auto command : std::array{EMBED_COMMAND, COMPILE_COMMAND}) {
    for (const auto arguments : callArguments(code, command)) {
      const auto words = wordsOf(arguments);
      for (auto index = std::size_t{0}; index + 1 < words.size(); ++index) {
        if (words[index] == NAME_WORD && isIdentifier(words[index + 1])) {
          generated.insert(std::string{words[index + 1]} +
                           std::string{HEADER_SUFFIX});
        }
      }
    }
  }
  for (const auto arguments : callArguments(code, FILE_COMMAND)) {
    const auto words = wordsOf(arguments);
    if (words.empty() || !equalsIgnoreCase(words.front(), CONFIGURE_WORD)) {
      continue;
    }
    for (auto index = std::size_t{1}; index + 1 < words.size(); ++index) {
      if (!equalsIgnoreCase(words[index], OUTPUT_WORD)) {
        continue;
      }
      const auto output = std::string{words[index + 1]};
      const auto slash = output.find_last_of('/');
      const auto base =
          slash == std::string::npos ? output : output.substr(slash + 1);
      if (endsWith(base, HEADER_SUFFIX)) {
        generated.insert(base);
      }
    }
  }
}

struct AngleIncludeSpec
{
  std::size_t index;
  std::size_t open;
  std::size_t end;
};

struct IncludeTargetSpec
{
  std::size_t index;
  std::string_view target;
  bool quoted;
};

class IncludeChecker
{
public:
  explicit IncludeChecker(IncludeContext context)
      : path_{context.path}, tokens_{std::move(context.tokens)},
        names_{context.names}
  {
  }

  std::vector<Violation> run()
  {
    for (auto index = std::size_t{0}; index < tokens_.size(); ++index) {
      if (startsDirective(index)) {
        checkDirective(index);
      }
    }
    return violations_;
  }

private:
  bool isPunctuator(std::size_t index, std::string_view text) const
  {
    return index < tokens_.size() &&
           tokens_[index].kind == TokenKind::punctuator &&
           tokens_[index].text == text;
  }

  bool startsDirective(std::size_t index) const
  {
    return isPunctuator(index, "#") &&
           (index == 0 || tokens_[index - 1].kind == TokenKind::endOfLine);
  }

  std::size_t lineEnd(std::size_t index) const
  {
    auto end = index;
    while (end < tokens_.size() && tokens_[end].kind != TokenKind::endOfLine) {
      ++end;
    }
    return end;
  }

  void report(std::size_t index, std::string message)
  {
    violations_.push_back(Violation{.path = path_,
                                    .line = tokens_[index].line,
                                    .message = std::move(message)});
  }

  void checkDirective(std::size_t index)
  {
    if (index + 1 >= tokens_.size() ||
        tokens_[index + 1].kind != TokenKind::identifier) {
      return;
    }
    const auto& name = tokens_[index + 1].text;
    if (name == INCLUDE_NEXT) {
      report(index, "#include_next is not allowed");
    }
    else if (name == "include") {
      checkInclude(index);
    }
  }

  void checkInclude(std::size_t index)
  {
    const auto end = lineEnd(index);
    const auto first = index + 2;
    if (first >= end) {
      report(index, "#include needs a header name");
      return;
    }
    const auto& token = tokens_[first];
    if (token.kind == TokenKind::literal && token.text.size() >= 2 &&
        token.text.front() == '"' && token.text.back() == '"') {
      if (first + 1 != end) {
        report(index, "malformed #include");
        return;
      }
      checkTarget(
          IncludeTargetSpec{.index = index,
                            .target = std::string_view{token.text}
                                          .substr(1, token.text.size() - 2),
                            .quoted = true});
    }
    else if (isPunctuator(first, "<")) {
      checkAngleInclude(
          AngleIncludeSpec{.index = index, .open = first, .end = end});
    }
    else if (token.kind == TokenKind::identifier) {
      report(index,
             "#include with a macro name is not allowed, name the header");
    }
    else {
      report(index, "malformed #include");
    }
  }

  void checkAngleInclude(AngleIncludeSpec spec)
  {
    auto close = spec.open + 1;
    while (close < spec.end && !isPunctuator(close, ">")) {
      ++close;
    }
    if (close >= spec.end || close + 1 != spec.end) {
      report(spec.index, "malformed #include");
      return;
    }
    auto target = std::string{};
    for (auto cursor = spec.open + 1; cursor < close; ++cursor) {
      target += tokens_[cursor].text;
    }
    checkTarget(IncludeTargetSpec{.index = spec.index,
                                  .target = target,
                                  .quoted = false});
  }

  void checkTarget(IncludeTargetSpec spec)
  {
    if (hasParentSegment(spec.target)) {
      report(spec.index, "include path must not use .. segments");
    }
    else if (spec.quoted) {
      checkQuoted(spec.index, spec.target);
    }
    else {
      checkAngle(spec.index, spec.target);
    }
  }

  bool isGenerated(std::string_view name, bool angle) const
  {
    if (angle) {
      return name == PUBLIC_GENERATED_HEADER;
    }
    return name == EMBEDDED_RUNTIME_HEADER ||
           names_.generated.contains(std::string{name});
  }

  void checkAngle(std::size_t index, std::string_view target)
  {
    if (startsWith(target, PUBLIC_PREFIX)) {
      if (!isGenerated(target, true) &&
          !names_.files.contains(std::string{INCLUDE_PREFIX} +
                                 std::string{target})) {
        report(index, "<" + std::string{target} +
                          "> is not a public header under include/");
      }
      return;
    }
    for (const auto root : PRIVATE_ROOTS) {
      if (names_.files.contains(std::string{root} + std::string{target})) {
        report(index, "<" + std::string{target} +
                          "> is a private header, include it with quotes");
        return;
      }
    }
  }

  void checkQuoted(std::size_t index, std::string_view target)
  {
    if (startsWith(path_, INCLUDE_PREFIX)) {
      report(index, "a header under include/ must not use quoted includes");
      return;
    }
    if (startsWith(target, PUBLIC_PREFIX)) {
      report(index,
             "\"" + std::string{target} +
                 "\" is a public header, include it with angle brackets");
      return;
    }
    if (isGenerated(target, false)) {
      return;
    }
    const auto roots = quoteRootsOf(path_);
    if (roots.empty()) {
      report(index, "quoted includes are only allowed under src/, tools/ and "
                    "tests/");
      return;
    }
    auto resolved = std::string{};
    for (const auto root : roots) {
      const auto candidate = std::string{root} + std::string{target};
      if (names_.files.contains(candidate)) {
        resolved = candidate;
        break;
      }
    }
    if (resolved.empty()) {
      report(index, "quoted include \"" + std::string{target} +
                        "\" does not resolve from the allowed roots");
      return;
    }
    const auto sibling = directoryOf(path_) + "/" + std::string{target};
    if (sibling != resolved && names_.files.contains(sibling)) {
      report(index, "quoted include \"" + std::string{target} +
                        "\" resolves from the including directory first");
    }
  }

  std::string path_;
  std::vector<Token> tokens_;
  const IncludeNames& names_;
  std::vector<Violation> violations_;
};
}

std::vector<Violation> checkIncludes(const std::vector<IncludeFile>& files)
{
  auto names = IncludeNames{};
  for (const auto& file : files) {
    names.files.insert(file.path);
    if (isCMakePath(file.path)) {
      addGeneratedHeaders(file.text, names.generated);
    }
  }
  auto violations = std::vector<Violation>{};
  for (const auto& file : files) {
    if (!isCppPath(file.path) || endsWith(file.path, ".in")) {
      continue;
    }
    auto scanned = scanSource(file.text);
    if (!scanned) {
      violations.push_back(Violation{.path = file.path,
                                     .line = errorLine(scanned.error()),
                                     .message = std::string{
                                         scanned.error().definition->message}});
      continue;
    }
    auto found =
        IncludeChecker{IncludeContext{.path = file.path,
                                      .tokens = tokenize(scanned->code),
                                      .names = names}}
            .run();
    violations.insert(violations.end(), found.begin(), found.end());
  }
  return violations;
}

Result<std::vector<Violation>>
checkIncludesTree(const std::filesystem::path& root)
{
  const auto files = listFiles(root);
  if (!files) {
    return tl::unexpected<Error>{files.error()};
  }
  auto sources = std::vector<IncludeFile>{};
  auto violations = std::vector<Violation>{};
  for (const auto& file : *files) {
    auto text = std::string{};
    const auto cpp = isCppPath(file) && !endsWith(file, ".in");
    if (cpp || isCMakePath(file)) {
      const auto contents = readFile(root / file);
      if (!contents) {
        violations.push_back(Violation{.path = file,
                                       .line = 0,
                                       .message = "file cannot be read"});
      }
      else {
        text = *contents;
      }
    }
    sources.push_back(IncludeFile{.path = file, .text = std::move(text)});
  }
  const auto found = checkIncludes(sources);
  violations.insert(violations.end(), found.begin(), found.end());
  return violations;
}
}
