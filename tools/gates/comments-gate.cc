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

std::size_t bracketEnd(std::string_view text, std::size_t open,
                       std::size_t level)
{
  const auto closer = "]" + std::string(level, '=') + "]";
  const auto close = text.find(closer, open + level + 2);
  return close == std::string_view::npos ? text.size() : close + closer.size();
}

std::size_t newlinesIn(std::string_view text, std::size_t from, std::size_t to)
{
  auto count = std::size_t{0};
  for (auto index = from; index < to; ++index) {
    if (text[index] == '\n') {
      ++count;
    }
  }
  return count;
}

std::size_t skipQuoted(std::string_view text, std::size_t cursor,
                       std::size_t& line)
{
  auto position = cursor + 1;
  while (position < text.size() && text[position] != '"') {
    if (text[position] == '\\' && position + 1 < text.size()) {
      ++position;
    }
    if (text[position] == '\n') {
      ++line;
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
          bracketEnd(text, cursor + 1, bracketLevel(text, cursor + 1));
      line += newlinesIn(text, cursor, end);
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
      const auto end = bracketEnd(text, cursor, bracketLevel(text, cursor));
      line += newlinesIn(text, cursor, end);
      cursor = end;
    }
    else if (current == '"') {
      cursor = skipQuoted(text, cursor, line);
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
