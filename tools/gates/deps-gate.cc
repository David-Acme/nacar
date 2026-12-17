#include "gates/deps-gate.hxx"

#include "gates/file-tree.hxx"
#include "gates/source-files.hxx"
#include "gates/source-scanner.hxx"
#include "gates/violation.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <tuple>
#include <utility>
#include <vector>

namespace nacar::gates
{
namespace
{
struct LayerRow
{
  std::string_view folder;
  std::string_view layer;
  int level = 0;
};

constexpr auto LAYER_TABLE = std::array<LayerRow, 24>{
    LayerRow{.folder = "base/async", .layer = "base", .level = -1},
    LayerRow{.folder = "base/error", .layer = "base", .level = -1},
    LayerRow{.folder = "base/id", .layer = "base", .level = -1},
    LayerRow{.folder = "base/json", .layer = "base", .level = -1},
    LayerRow{.folder = "base/locale", .layer = "base", .level = -1},
    LayerRow{.folder = "base/log", .layer = "base", .level = -1},
    LayerRow{.folder = "base/memory", .layer = "base", .level = -1},
    LayerRow{.folder = "base/money", .layer = "base", .level = -1},
    LayerRow{.folder = "base/text", .layer = "base", .level = -1},
    LayerRow{.folder = "base/time", .layer = "base", .level = -1},
    LayerRow{.folder = "base/validate", .layer = "base", .level = -1},
    LayerRow{.folder = "platform", .layer = "platform", .level = 0},
    LayerRow{.folder = "gpu", .layer = "gpu", .level = 1},
    LayerRow{.folder = "render", .layer = "render", .level = 2},
    LayerRow{.folder = "text", .layer = "text", .level = 3},
    LayerRow{.folder = "layout", .layer = "layout", .level = 4},
    LayerRow{.folder = "scene", .layer = "scene", .level = 4},
    LayerRow{.folder = "frame", .layer = "frame", .level = 5},
    LayerRow{.folder = "runtime", .layer = "runtime", .level = 5},
    LayerRow{.folder = "input", .layer = "input", .level = 6},
    LayerRow{.folder = "app", .layer = "app", .level = 6},
    LayerRow{.folder = "compiler", .layer = "compiler", .level = 7},
    LayerRow{.folder = "kit", .layer = "kit", .level = 8},
    LayerRow{.folder = "capi", .layer = "capi", .level = 9},
};

constexpr auto SRC_PREFIX = std::string_view{"src/"};
constexpr auto PUBLIC_PREFIX = std::string_view{"include/nacar/"};
constexpr auto NACAR_NAMESPACE = std::string_view{"nacar::"};
constexpr auto NACAR_INCLUDE = std::string_view{"nacar/"};
constexpr auto INCLUDE_KEYWORD = std::string_view{"include"};
constexpr auto TEST_FOLDER = std::string_view{"test"};
constexpr auto CAPI_FOLDER = std::string_view{"capi"};
constexpr auto BLANKS = std::string_view{" \t\r"};
constexpr auto VARIABLE_OPEN = std::string_view{"${"};
constexpr auto ALIAS_KEYWORD = std::string_view{"ALIAS"};
constexpr auto APPEND_KEYWORD = std::string_view{"APPEND"};
constexpr auto GENEX_OPEN = std::string_view{"$<"};
constexpr auto NAME_DELIMITERS = std::string_view{";,<>$:()\" \t\r\n"};

struct Site
{
  std::string path;
  std::size_t line = 0;
};

struct Reference
{
  std::string from;
  std::string to;
  Site site;
};

struct Edge
{
  std::string from;
  std::string to;
  Site site;
  bool declared = false;
};

struct CmakeToken
{
  std::string text;
  std::size_t line = 0;
};

struct CmakeCall
{
  std::string name;
  std::vector<CmakeToken> args;
  std::size_t line = 0;
};

struct CmakeModule
{
  std::string name;
  std::vector<CmakeToken> depends;
};

struct IncludeDirective
{
  std::string target;
  bool angle = false;
  std::size_t line = 0;
};

enum class Section : std::uint8_t
{
  other,
  name,
  depends
};

enum class Mark : std::uint8_t
{
  active,
  done
};

bool isIdentifierStart(char value)
{
  return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z') ||
         value == '_';
}

bool isIdentifierPart(char value)
{
  return isIdentifierStart(value) || (value >= '0' && value <= '9');
}

bool isBlank(char value)
{
  return value == ' ' || value == '\t' || value == '\r';
}

bool startsWithPath(std::string_view folder, std::string_view prefix)
{
  if (!folder.starts_with(prefix)) {
    return false;
  }
  return folder.size() == prefix.size() || folder[prefix.size()] == '/';
}

std::string_view parentOf(std::string_view path)
{
  const auto slash = path.find_last_of('/');
  return slash == std::string_view::npos ? std::string_view{}
                                         : path.substr(0, slash);
}

std::string_view trimmed(std::string_view text)
{
  const auto first = text.find_first_not_of(BLANKS);
  return first == std::string_view::npos ? std::string_view{}
                                         : text.substr(first);
}

const LayerRow* rowOf(std::string_view folder)
{
  for (const auto& row : LAYER_TABLE) {
    if (startsWithPath(folder, row.folder)) {
      return &row;
    }
  }
  return nullptr;
}

std::string publicFolderOf(std::string_view relative)
{
  const auto folder = parentOf(relative);
  return folder.empty() ? std::string{CAPI_FOLDER} : std::string{folder};
}

std::string folderOfSource(std::string_view path)
{
  if (path.starts_with(PUBLIC_PREFIX)) {
    return publicFolderOf(path.substr(PUBLIC_PREFIX.size()));
  }
  return std::string{parentOf(path.substr(SRC_PREFIX.size()))};
}

bool siteBefore(const Site& left, const Site& right)
{
  return std::tie(left.path, left.line) < std::tie(right.path, right.line);
}

bool violationBefore(const Violation& left, const Violation& right)
{
  return std::tie(left.path, left.line, left.message) <
         std::tie(right.path, right.line, right.message);
}

bool allowedDirection(const LayerRow& from, const LayerRow& to)
{
  if (from.layer == to.layer) {
    return true;
  }
  if (to.level != from.level) {
    return to.level < from.level;
  }
  return &to < &from;
}

std::string directionMessage(const LayerRow& from, const LayerRow& to)
{
  const auto tail =
      to.level > from.level
          ? std::string_view{", which is above it"}
          : std::string_view{", which is at its level and declared after it"};
  return "layer " + std::string{from.layer} + " must not depend on layer " +
         std::string{to.layer} + std::string{tail};
}

bool genexBalanced(std::string_view text)
{
  auto depth = std::size_t{0};
  for (auto position = std::size_t{0}; position < text.size(); ++position) {
    if (text.substr(position).starts_with(GENEX_OPEN)) {
      ++depth;
      ++position;
    }
    else if (text[position] == '>') {
      if (depth == 0) {
        return false;
      }
      --depth;
    }
  }
  return depth == 0;
}

std::vector<std::string_view> targetsIn(std::string_view text)
{
  auto targets = std::vector<std::string_view>{};
  auto start = text.find(NACAR_NAMESPACE);
  while (start != std::string_view::npos) {
    start += NACAR_NAMESPACE.size();
    const auto end =
        std::min(text.find_first_of(NAME_DELIMITERS, start), text.size());
    targets.push_back(text.substr(start, end - start));
    start = text.find(NACAR_NAMESPACE, end);
  }
  return targets;
}

bool isAliasDeclaration(const CmakeCall& call)
{
  return call.name == "add_library" && call.args.size() >= 2 &&
         call.args.front().text.starts_with(NACAR_NAMESPACE) &&
         call.args[1].text == ALIAS_KEYWORD;
}

class CmakeParser
{
public:
  explicit CmakeParser(std::string_view text) : text_{text} {}

  std::vector<CmakeCall> run()
  {
    while (cursor_ < text_.size()) {
      const auto current = text_[cursor_];
      if (current == '\n') {
        ++line_;
        ++cursor_;
      }
      else if (current == '#') {
        skipLine();
      }
      else if (isIdentifierStart(current)) {
        readCall();
      }
      else {
        ++cursor_;
      }
    }
    return calls_;
  }

private:
  void skipLine()
  {
    while (cursor_ < text_.size() && text_[cursor_] != '\n') {
      ++cursor_;
    }
  }

  void readCall()
  {
    const auto callLine = line_;
    const auto start = cursor_;
    while (cursor_ < text_.size() && isIdentifierPart(text_[cursor_])) {
      ++cursor_;
    }
    const auto name = std::string{text_.substr(start, cursor_ - start)};
    while (cursor_ < text_.size() && isBlank(text_[cursor_])) {
      ++cursor_;
    }
    if (cursor_ >= text_.size() || text_[cursor_] != '(') {
      return;
    }
    ++cursor_;
    calls_.push_back(
        CmakeCall{.name = name, .args = readArguments(), .line = callLine});
  }

  std::vector<CmakeToken> readArguments()
  {
    auto args = std::vector<CmakeToken>{};
    auto depth = std::size_t{0};
    auto token = CmakeToken{};
    const auto flush = [&args, &token] {
      if (!token.text.empty()) {
        args.push_back(std::move(token));
        token = CmakeToken{};
      }
    };
    while (cursor_ < text_.size()) {
      const auto current = text_[cursor_];
      if (current == ')' && depth == 0) {
        ++cursor_;
        break;
      }
      if (current == '"') {
        flush();
        readQuoted(args);
      }
      else if (current == '#' && token.text.empty()) {
        skipLine();
      }
      else if (current == '\n') {
        flush();
        ++line_;
        ++cursor_;
      }
      else if (isBlank(current)) {
        flush();
        ++cursor_;
      }
      else {
        if (token.text.empty()) {
          token.line = line_;
        }
        if (current == '(') {
          ++depth;
        }
        if (current == ')') {
          --depth;
        }
        token.text += current;
        ++cursor_;
      }
    }
    flush();
    return args;
  }

  void readQuoted(std::vector<CmakeToken>& args)
  {
    const auto quoteLine = line_;
    ++cursor_;
    auto value = std::string{};
    while (cursor_ < text_.size() && text_[cursor_] != '"') {
      if (text_[cursor_] == '\n') {
        ++line_;
      }
      value += text_[cursor_];
      ++cursor_;
    }
    if (cursor_ < text_.size()) {
      ++cursor_;
    }
    args.push_back(CmakeToken{.text = std::move(value), .line = quoteLine});
  }

  std::string_view text_;
  std::size_t cursor_ = 0;
  std::size_t line_ = 1;
  std::vector<CmakeCall> calls_;
};

std::map<std::string, std::vector<CmakeToken>>
variablesOf(const std::vector<CmakeCall>& calls)
{
  auto variables = std::map<std::string, std::vector<CmakeToken>>{};
  for (const auto& call : calls) {
    if (call.name == "set" && !call.args.empty()) {
      auto& values = variables[call.args.front().text];
      values.insert(values.end(), call.args.begin() + 1, call.args.end());
    }
    else if (call.name == "list" && call.args.size() >= 2 &&
             call.args.front().text == APPEND_KEYWORD) {
      auto& values = variables[call.args[1].text];
      values.insert(values.end(), call.args.begin() + 2, call.args.end());
    }
  }
  return variables;
}

CmakeModule moduleOf(const CmakeCall& call)
{
  auto module = CmakeModule{};
  auto section = Section::other;
  for (const auto& arg : call.args) {
    if (arg.text == "NAME") {
      section = Section::name;
    }
    else if (arg.text == "DEPENDS") {
      section = Section::depends;
    }
    else if (arg.text == "SOURCES" || arg.text == "INTERFACE") {
      section = Section::other;
    }
    else if (section == Section::name) {
      module.name = arg.text;
      section = Section::other;
    }
    else if (section == Section::depends) {
      module.depends.push_back(arg);
    }
  }
  return module;
}

bool inComment(const std::vector<Comment>& comments, std::size_t line)
{
  return std::ranges::any_of(comments, [line](const Comment& comment) {
    return comment.line <= line && line <= comment.endLine;
  });
}

std::optional<IncludeDirective> includeOf(std::string_view content,
                                          std::size_t line)
{
  auto rest = trimmed(content);
  if (!rest.starts_with('#')) {
    return std::nullopt;
  }
  rest = trimmed(rest.substr(1));
  if (!rest.starts_with(INCLUDE_KEYWORD)) {
    return std::nullopt;
  }
  rest = trimmed(rest.substr(INCLUDE_KEYWORD.size()));
  if (rest.empty() || (rest.front() != '<' && rest.front() != '"')) {
    return std::nullopt;
  }
  const auto angle = rest.front() == '<';
  const auto close = rest.find(angle ? '>' : '"', 1);
  if (close == std::string_view::npos) {
    return std::nullopt;
  }
  return IncludeDirective{.target = std::string{rest.substr(1, close - 1)},
                          .angle = angle,
                          .line = line};
}

std::vector<IncludeDirective> includesOf(std::string_view text,
                                         const std::vector<Comment>& comments)
{
  auto includes = std::vector<IncludeDirective>{};
  auto line = std::size_t{1};
  auto start = std::size_t{0};
  while (true) {
    auto end = text.find('\n', start);
    if (end == std::string_view::npos) {
      end = text.size();
    }
    if (!inComment(comments, line)) {
      const auto found = includeOf(text.substr(start, end - start), line);
      if (found) {
        includes.push_back(*found);
      }
    }
    if (end == text.size()) {
      break;
    }
    start = end + 1;
    ++line;
  }
  return includes;
}

std::optional<std::string> targetFolderOf(const IncludeDirective& include)
{
  if (include.target.starts_with(NACAR_INCLUDE)) {
    auto folder = publicFolderOf(
        std::string_view{include.target}.substr(NACAR_INCLUDE.size()));
    if (startsWithPath(folder, TEST_FOLDER)) {
      return std::nullopt;
    }
    return folder;
  }
  const auto folder = parentOf(include.target);
  if (include.angle || folder.empty() || !rowOf(folder)) {
    return std::nullopt;
  }
  return std::string{folder};
}

class CycleSearch
{
public:
  explicit CycleSearch(const std::vector<Edge>& edges)
  {
    for (const auto& edge : edges) {
      graph_.try_emplace(edge.to);
      if (edge.from != edge.to) {
        const auto [position, inserted] =
            graph_[edge.from].try_emplace(edge.to, edge.site);
        if (!inserted && siteBefore(edge.site, position->second)) {
          position->second = edge.site;
        }
      }
    }
  }

  std::vector<Violation> run()
  {
    for (const auto& entry : graph_) {
      if (!marks_.contains(entry.first)) {
        search(entry.first);
      }
    }
    return violations_;
  }

private:
  using Targets = std::map<std::string, Site>;

  struct Frame
  {
    const std::string* node = nullptr;
    const Targets* targets = nullptr;
    Targets::const_iterator next;
  };

  void search(const std::string& start)
  {
    auto frames = std::vector<Frame>{};
    enter(start, frames);
    while (!frames.empty()) {
      auto& frame = frames.back();
      if (frame.next == frame.targets->end()) {
        marks_[*frame.node] = Mark::done;
        path_.pop_back();
        frames.pop_back();
        continue;
      }
      const auto& next = *frame.next;
      ++frame.next;
      const auto mark = marks_.find(next.first);
      if (mark == marks_.end()) {
        enter(next.first, frames);
      }
      else if (mark->second == Mark::active) {
        report(next.first, next.second);
      }
    }
  }

  void enter(const std::string& node, std::vector<Frame>& frames)
  {
    marks_[node] = Mark::active;
    path_.push_back(node);
    const auto& targets = graph_.find(node)->second;
    frames.push_back(
        Frame{.node = &node, .targets = &targets, .next = targets.begin()});
  }

  void report(const std::string& target, const Site& site)
  {
    auto message = std::string{"dependency cycle: "};
    for (auto position = std::ranges::find(path_, target);
         position != path_.end(); ++position) {
      message += *position + " -> ";
    }
    message += target;
    violations_.push_back(Violation{.path = site.path,
                                    .line = site.line,
                                    .message = std::move(message)});
  }

  std::map<std::string, Targets> graph_;
  std::map<std::string, Mark> marks_;
  std::vector<std::string> path_;
  std::vector<Violation> violations_;
};

class DependencyAnalysis
{
public:
  void addCmakeFile(std::string_view path, std::string_view text)
  {
    currentPath_ = std::string{path};
    currentFolder_ = std::string{parentOf(path.substr(SRC_PREFIX.size()))};
    const auto calls = CmakeParser{text}.run();
    variables_ = variablesOf(calls);
    for (const auto& call : calls) {
      addCall(call);
    }
  }

  void addSourceFile(std::string_view path, std::string_view text)
  {
    const auto folder = folderOfSource(path);
    if (path.starts_with(PUBLIC_PREFIX) &&
        startsWithPath(folder, TEST_FOLDER)) {
      return;
    }
    const auto file = std::string{path};
    markFolder(folder, Site{.path = file, .line = 0});
    const auto scanned = scanSource(text);
    if (!scanned) {
      violations_.push_back(
          Violation{.path = file,
                    .line = errorLine(scanned.error()),
                    .message =
                        std::string{scanned.error().definition->message}});
      return;
    }
    for (const auto& include : includesOf(text, scanned->comments)) {
      const auto target = targetFolderOf(include);
      if (target) {
        const auto site = Site{.path = file, .line = include.line};
        markFolder(*target, site);
        includeReferences_.push_back(
            Reference{.from = folder, .to = *target, .site = site});
      }
    }
  }

  std::vector<Violation> finish()
  {
    auto edges = declaredEdges();
    for (const auto& reference : includeReferences_) {
      edges.push_back(Edge{.from = nodeOf(reference.from),
                           .to = nodeOf(reference.to),
                           .site = reference.site,
                           .declared = false});
    }
    checkFolders();
    checkEdges(edges);
    auto cycles = CycleSearch{edges}.run();
    violations_.insert(violations_.end(), cycles.begin(), cycles.end());
    std::ranges::stable_sort(violations_, violationBefore);
    return violations_;
  }

private:
  void addCall(const CmakeCall& call)
  {
    if (call.name == "nacar_module") {
      const auto module = moduleOf(call);
      declare(module.name, call.line);
      addReferences(module.depends);
    }
    else if (isAliasDeclaration(call)) {
      declare(std::string{call.args.front().text.substr(
                  NACAR_NAMESPACE.size())},
              call.line);
    }
    else if (call.name == "target_link_libraries" && !call.args.empty()) {
      addReferences(
          std::vector<CmakeToken>(call.args.begin() + 1, call.args.end()));
    }
  }

  void declare(const std::string& name, std::size_t line)
  {
    declaredFolder_.try_emplace(name, currentFolder_);
    declaredFolders_.insert(currentFolder_);
    markFolder(currentFolder_, Site{.path = currentPath_, .line = line});
  }

  void addReferences(const std::vector<CmakeToken>& tokens)
  {
    for (const auto& raw : tokens) {
      const auto token = CmakeToken{.text = expandText(raw), .line = raw.line};
      if (token.text.find(GENEX_OPEN) != std::string::npos &&
          !genexBalanced(token.text)) {
        violations_.push_back(
            Violation{.path = currentPath_,
                      .line = token.line,
                      .message = "cannot parse generator expression '" +
                                 token.text +
                                 "': '$<' and '>' do not pair up"});
      }
      for (const auto target : targetsIn(token.text)) {
        const auto site = Site{.path = currentPath_, .line = token.line};
        markFolder(currentFolder_, site);
        cmakeReferences_.push_back(Reference{.from = currentFolder_,
                                             .to = std::string{target},
                                             .site = site});
      }
    }
  }

  std::string expandText(const CmakeToken& token)
  {
    auto text = std::string{};
    auto rest = std::string_view{token.text};
    for (auto open = rest.find(VARIABLE_OPEN); open != std::string_view::npos;
         open = rest.find(VARIABLE_OPEN)) {
      const auto close = rest.find('}', open);
      if (close == std::string_view::npos) {
        break;
      }
      text += rest.substr(0, open);
      text += valueOf(rest.substr(open + VARIABLE_OPEN.size(),
                                  close - open - VARIABLE_OPEN.size()),
                      token);
      rest = rest.substr(close + 1);
    }
    return text + std::string{rest};
  }

  std::string valueOf(std::string_view name, const CmakeToken& token)
  {
    const auto found = variables_.find(std::string{name});
    if (found == variables_.end()) {
      violations_.push_back(
          Violation{.path = currentPath_,
                    .line = token.line,
                    .message = "cannot resolve ${" + std::string{name} +
                               "}: this CMake file does not set it"});
      return {};
    }
    auto value = std::string{};
    for (const auto& item : found->second) {
      value += item.text + ";";
    }
    return value;
  }

  void markFolder(const std::string& folder, const Site& site)
  {
    const auto [position, inserted] = checkedFolders_.try_emplace(folder, site);
    if (!inserted && siteBefore(site, position->second)) {
      position->second = site;
    }
  }

  std::string nodeOf(std::string_view folder) const
  {
    auto candidate = std::string{folder};
    while (!declaredFolders_.contains(candidate)) {
      if (candidate.empty()) {
        return std::string{folder};
      }
      candidate = std::string{parentOf(candidate)};
    }
    return candidate;
  }

  std::vector<Edge> declaredEdges()
  {
    auto edges = std::vector<Edge>{};
    for (const auto& reference : cmakeReferences_) {
      const auto found = declaredFolder_.find(reference.to);
      if (found == declaredFolder_.end()) {
        violations_.push_back(
            Violation{.path = reference.site.path,
                      .line = reference.site.line,
                      .message = "nacar::" + reference.to +
                                 " is not declared under src/"});
        continue;
      }
      edges.push_back(Edge{.from = nodeOf(reference.from),
                           .to = nodeOf(found->second),
                           .site = reference.site,
                           .declared = true});
    }
    return edges;
  }

  void checkFolders()
  {
    for (const auto& [folder, site] : checkedFolders_) {
      if (!rowOf(folder)) {
        violations_.push_back(
            Violation{.path = site.path,
                      .line = site.line,
                      .message = "layer table has no row for folder '" +
                                 folder + "'"});
      }
    }
  }

  void checkEdges(const std::vector<Edge>& edges)
  {
    auto declared = std::set<std::pair<std::string, std::string>>{};
    for (const auto& edge : edges) {
      if (edge.declared) {
        declared.emplace(edge.from, edge.to);
      }
    }
    for (const auto& edge : edges) {
      if (edge.from == edge.to) {
        continue;
      }
      const auto* fromRow = rowOf(edge.from);
      const auto* toRow = rowOf(edge.to);
      if (fromRow == nullptr || toRow == nullptr) {
        continue;
      }
      if (!allowedDirection(*fromRow, *toRow)) {
        violations_.push_back(
            Violation{.path = edge.site.path,
                      .line = edge.site.line,
                      .message = directionMessage(*fromRow, *toRow)});
      }
      if (!edge.declared && !declared.contains(std::pair{edge.from, edge.to})) {
        violations_.push_back(
            Violation{.path = edge.site.path,
                      .line = edge.site.line,
                      .message = "undeclared dependency on " + edge.to +
                                 ", which " + edge.from +
                                 " does not list in DEPENDS"});
      }
    }
  }

  std::string currentPath_;
  std::string currentFolder_;
  std::map<std::string, std::vector<CmakeToken>> variables_;
  std::map<std::string, std::string> declaredFolder_;
  std::set<std::string> declaredFolders_;
  std::map<std::string, Site> checkedFolders_;
  std::vector<Reference> cmakeReferences_;
  std::vector<Reference> includeReferences_;
  std::vector<Violation> violations_;
};
}

std::vector<Violation>
checkDependencies(const std::vector<DependencyFile>& files)
{
  auto analysis = DependencyAnalysis{};
  for (const auto& file : files) {
    if (file.path.starts_with(SRC_PREFIX) && isCmakePath(file.path)) {
      analysis.addCmakeFile(file.path, file.text);
    }
    else if (isCppPath(file.path) && (file.path.starts_with(SRC_PREFIX) ||
                                      file.path.starts_with(PUBLIC_PREFIX))) {
      analysis.addSourceFile(file.path, file.text);
    }
  }
  return analysis.finish();
}

Result<std::vector<Violation>> checkDeps(const std::filesystem::path& root)
{
  const auto files = listFiles(root);
  if (!files) {
    return tl::unexpected<Error>{files.error()};
  }
  auto sources = std::vector<DependencyFile>{};
  auto violations = std::vector<Violation>{};
  for (const auto& file : *files) {
    if (!file.starts_with(SRC_PREFIX) && !file.starts_with(PUBLIC_PREFIX)) {
      continue;
    }
    const auto text = readFile(root / file);
    if (!text) {
      violations.push_back(
          Violation{.path = file, .line = 0, .message = "file cannot be read"});
      continue;
    }
    sources.push_back(DependencyFile{.path = file, .text = *text});
  }
  const auto found = checkDependencies(sources);
  violations.insert(violations.end(), found.begin(), found.end());
  return violations;
}
}
