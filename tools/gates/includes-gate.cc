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
constexpr auto GENERATED_HEADERS =
    std::array<std::string_view, 7>{"nacar/base/log/log-config.hxx",
                                    "tzdata-config.hxx",
                                    "embedded-file.hxx",
                                    "jsonTestSuiteFiles.hxx",
                                    "embedFixtureFiles.hxx",
                                    "cldrPluralSampleFiles.hxx",
                                    "cldrPluralToolFiles.hxx"};
constexpr auto PUBLIC_PREFIX = std::string_view{"nacar/"};
constexpr auto INCLUDE_PREFIX = std::string_view{"include/"};
constexpr auto TESTS_PREFIX = std::string_view{"tests/"};
constexpr auto SRC_ROOT = std::string_view{"src/"};
constexpr auto TOOLS_ROOT = std::string_view{"tools/"};
constexpr auto SUPPORT_ROOT = std::string_view{"tests/support/"};
constexpr auto PRIVATE_ROOTS =
    std::array<std::string_view, 3>{SRC_ROOT, TOOLS_ROOT, SUPPORT_ROOT};
constexpr auto INCLUDE_NEXT = std::string_view{"include_next"};

bool contains(const auto& names, std::string_view text)
{
  return std::ranges::find(names, text) != names.end();
}

bool isGenerated(std::string_view name, bool angle)
{
  return contains(GENERATED_HEADERS, name) &&
         startsWith(name, PUBLIC_PREFIX) == angle;
}

bool hasParentSegment(std::string_view target)
{
  return target == ".." || target.starts_with("../") ||
         target.ends_with("/..") ||
         target.find("/../") != std::string_view::npos;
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

class IncludeChecker
{
public:
  IncludeChecker(std::string_view path, std::vector<Token> tokens,
                 const std::unordered_set<std::string>& files)
      : path_{path}, tokens_{std::move(tokens)}, files_{files}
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
      checkTarget(index,
                  std::string_view{token.text}.substr(1, token.text.size() - 2),
                  true);
    }
    else if (isPunctuator(first, "<")) {
      checkAngleInclude(index, first, end);
    }
    else if (token.kind == TokenKind::identifier) {
      report(index,
             "#include with a macro name is not allowed, name the header");
    }
    else {
      report(index, "malformed #include");
    }
  }

  void checkAngleInclude(std::size_t index, std::size_t open, std::size_t end)
  {
    auto close = open + 1;
    while (close < end && !isPunctuator(close, ">")) {
      ++close;
    }
    if (close >= end || close + 1 != end) {
      report(index, "malformed #include");
      return;
    }
    auto target = std::string{};
    for (auto cursor = open + 1; cursor < close; ++cursor) {
      target += tokens_[cursor].text;
    }
    checkTarget(index, target, false);
  }

  void checkTarget(std::size_t index, std::string_view target, bool quoted)
  {
    if (hasParentSegment(target)) {
      report(index, "include path must not use .. segments");
    }
    else if (quoted) {
      checkQuoted(index, target);
    }
    else {
      checkAngle(index, target);
    }
  }

  void checkAngle(std::size_t index, std::string_view target)
  {
    if (startsWith(target, PUBLIC_PREFIX)) {
      if (!isGenerated(target, true) &&
          !files_.contains(std::string{INCLUDE_PREFIX} + std::string{target})) {
        report(index, "<" + std::string{target} +
                          "> is not a public header under include/");
      }
      return;
    }
    for (const auto root : PRIVATE_ROOTS) {
      if (files_.contains(std::string{root} + std::string{target})) {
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
      if (files_.contains(candidate)) {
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
    if (sibling != resolved && files_.contains(sibling)) {
      report(index, "quoted include \"" + std::string{target} +
                        "\" resolves from the including directory first");
    }
  }

  std::string path_;
  std::vector<Token> tokens_;
  const std::unordered_set<std::string>& files_;
  std::vector<Violation> violations_;
};
}

std::vector<Violation> checkIncludes(const std::vector<IncludeFile>& files)
{
  auto known = std::unordered_set<std::string>{};
  for (const auto& file : files) {
    known.insert(file.path);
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
        IncludeChecker{file.path, tokenize(scanned->code), known}.run();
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
    if (isCppPath(file) && !endsWith(file, ".in")) {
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
