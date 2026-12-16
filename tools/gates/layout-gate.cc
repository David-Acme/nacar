#include "gates/layout-gate.hxx"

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
constexpr auto ALLOWED_ROOTS =
    std::array<std::string_view, 7>{"include/", "src/",   "tests/",   "tools/",
                                    "plugins/", "hosts/", "examples/"};
constexpr auto BANNED_DIRECTORIES =
    std::array<std::string_view, 6>{"scripts", "utils",   "util",
                                    "common",  "helpers", "misc"};
constexpr auto ROOT_MARKDOWN =
    std::array<std::string_view, 3>{"README.md", "RULES.md", "CONTEXT.md"};
constexpr auto HXX_IN_SUFFIX = std::string_view{".hxx.in"};
constexpr auto NACAR_HEADER = std::string_view{"include/nacar/nacar.h"};

bool contains(const auto& names, std::string_view text)
{
  return std::ranges::find(names, text) != names.end();
}

std::string_view baseName(std::string_view path)
{
  return path.substr(path.find_last_of('/') + 1);
}

std::string_view stemOf(std::string_view name)
{
  if (endsWith(name, HXX_IN_SUFFIX)) {
    return name.substr(0, name.size() - HXX_IN_SUFFIX.size());
  }
  return name.substr(0, name.find_last_of('.'));
}

bool isKebabCase(std::string_view stem)
{
  if (stem.empty() || stem.front() == '-' || stem.back() == '-') {
    return false;
  }
  auto previousDash = false;
  for (const auto value : stem) {
    const auto dash = value == '-';
    const auto allowed = dash || (value >= 'a' && value <= 'z') ||
                         (value >= '0' && value <= '9');
    if (!allowed || (dash && previousDash)) {
      return false;
    }
    previousDash = dash;
  }
  return true;
}

bool hasBannedDirectory(std::string_view path)
{
  auto remaining = path;
  while (true) {
    const auto slash = remaining.find('/');
    if (slash == std::string_view::npos) {
      return false;
    }
    if (contains(BANNED_DIRECTORIES, remaining.substr(0, slash))) {
      return true;
    }
    remaining.remove_prefix(slash + 1);
  }
}

bool inAllowedRoot(std::string_view path)
{
  return std::ranges::any_of(ALLOWED_ROOTS, [path](std::string_view root) {
    return startsWith(path, root);
  });
}

bool startsWithPragmaOnce(const std::vector<Token>& tokens)
{
  auto index = std::size_t{0};
  while (index < tokens.size() && tokens[index].kind == TokenKind::endOfLine) {
    ++index;
  }
  return index + 2 < tokens.size() && tokens[index].text == "#" &&
         tokens[index + 1].text == "pragma" && tokens[index + 2].text == "once";
}
}

std::vector<Violation> checkLayout(std::string_view path, std::string_view text)
{
  auto violations = std::vector<Violation>{};
  const auto add = [&violations, path](std::string message) {
    violations.push_back(Violation{.path = std::string{path},
                                   .line = 0,
                                   .message = std::move(message)});
  };
  if (hasBannedDirectory(path)) {
    add("directory name not allowed (scripts, utils, util, common, helpers, "
        "misc)");
  }
  if (isCppPath(path)) {
    if (!inAllowedRoot(path)) {
      add("C or C++ file outside include, src, tests, tools, plugins, hosts or "
          "examples");
    }
    if (!isKebabCase(stemOf(baseName(path)))) {
      add("file name must be kebab-case");
    }
    if (startsWith(path, "tests/unit/") && !endsWith(path, "-test.cc")) {
      add("unit test file name must end in -test.cc");
    }
    if (!endsWith(path, ".hxx.in") &&
        (endsWith(path, ".hxx") || endsWith(path, ".h")) &&
        path != NACAR_HEADER) {
      const auto scanned = scanSource(text);
      if (scanned && !startsWithPragmaOnce(tokenize(scanned->code))) {
        add("header must start with #pragma once");
      }
    }
  }
  if (endsWith(path, ".md") && !startsWith(path, "docs/") &&
      !contains(ROOT_MARKDOWN, path)) {
    add("markdown is only allowed under docs/ or as README.md, RULES.md or "
        "CONTEXT.md");
  }
  return violations;
}
}
