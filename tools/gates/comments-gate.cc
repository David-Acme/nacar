#include "gates/comments-gate.hxx"

#include "gates/source-files.hxx"
#include "gates/source-scanner.hxx"
#include "gates/violation.hxx"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto NOT_BRACKET = std::string_view::npos;

std::size_t bracketLevel(std::string_view text, std::size_t open)
{
  if (open >= text.size() || text[open] != '[') {
    return NOT_BRACKET;
  }
  auto cursor = open + 1;
  while (cursor < text.size() && text[cursor] == '=') {
    ++cursor;
  }
  if (cursor < text.size() && text[cursor] == '[') {
    return cursor - open - 1;
  }
  return NOT_BRACKET;
}

struct BracketEndSpec
{
  std::string_view text;
  std::size_t open;
  std::size_t level;
};

struct NewlineCountSpec
{
  std::string_view text;
  std::size_t from;
  std::size_t to;
};

struct QuotedSpec
{
  std::string_view text;
  std::size_t cursor;
  std::size_t& line;
};

std::size_t bracketEnd(BracketEndSpec spec)
{
  const auto closer = "]" + std::string(spec.level, '=') + "]";
  const auto close = spec.text.find(closer, spec.open + spec.level + 2);
  return close == std::string_view::npos ? spec.text.size()
                                         : close + closer.size();
}

std::size_t newlinesIn(NewlineCountSpec spec)
{
  auto count = std::size_t{0};
  for (auto index = spec.from; index < spec.to; ++index) {
    if (spec.text[index] == '\n') {
      ++count;
    }
  }
  return count;
}

std::size_t skipQuoted(QuotedSpec spec)
{
  auto position = spec.cursor + 1;
  while (position < spec.text.size() && spec.text[position] != '"') {
    if (spec.text[position] == '\\' && position + 1 < spec.text.size()) {
      ++position;
    }
    if (spec.text[position] == '\n') {
      ++spec.line;
    }
    ++position;
  }
  return position + 1;
}
}

std::vector<Comment> cmakeComments(std::string_view text)
{
  auto comments = std::vector<Comment>{};
  auto line = std::size_t{1};
  auto cursor = std::size_t{0};
  while (cursor < text.size()) {
    const auto current = text[cursor];
    if (current == '\n') {
      ++line;
      ++cursor;
    }
    else if (current == '#' && bracketLevel(text, cursor + 1) != NOT_BRACKET) {
      const auto start = line;
      const auto end =
          bracketEnd(BracketEndSpec{.text = text,
                                    .open = cursor + 1,
                                    .level = bracketLevel(text, cursor + 1)});
      line +=
          newlinesIn(NewlineCountSpec{.text = text, .from = cursor, .to = end});
      comments.push_back(Comment{.line = start, .endLine = line});
      cursor = end;
    }
    else if (current == '#') {
      const auto end = text.find('\n', cursor);
      const auto stop = end == std::string_view::npos ? text.size() : end;
      comments.push_back(Comment{.line = line, .endLine = line});
      cursor = stop;
    }
    else if (bracketLevel(text, cursor) != NOT_BRACKET) {
      const auto end =
          bracketEnd(BracketEndSpec{.text = text,
                                    .open = cursor,
                                    .level = bracketLevel(text, cursor)});
      line +=
          newlinesIn(NewlineCountSpec{.text = text, .from = cursor, .to = end});
      cursor = end;
    }
    else if (current == '"') {
      cursor =
          skipQuoted(QuotedSpec{.text = text, .cursor = cursor, .line = line});
    }
    else if (current == '\\' && cursor + 1 < text.size()) {
      if (text[cursor + 1] == '\n') {
        ++line;
      }
      cursor += 2;
    }
    else {
      ++cursor;
    }
  }
  return comments;
}

std::vector<Violation> checkComments(std::string_view path,
                                     std::string_view text)
{
  if (!isCmakePath(path) && !isCppPath(path)) {
    return {};
  }
  auto comments = std::vector<Comment>{};
  if (isCmakePath(path)) {
    comments = cmakeComments(text);
  }
  else {
    auto scanned = scanSource(text);
    if (!scanned) {
      return {Violation{.path = std::string{path},
                        .line = errorLine(scanned.error()),
                        .message =
                            std::string{scanned.error().definition->message}}};
    }
    comments = scanned->comments;
  }
  auto violations = std::vector<Violation>{};
  for (const auto& comment : comments) {
    violations.push_back(
        Violation{.path = std::string{path},
                  .line = comment.line,
                  .message =
                      "comment not allowed; documentation lives in docs/"});
  }
  return violations;
}
}
