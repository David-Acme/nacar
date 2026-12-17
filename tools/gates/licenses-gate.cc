#include "gates/licenses-gate.hxx"

#include "gates/file-tree.hxx"
#include "gates/source-files.hxx"
#include "gates/violation.hxx"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <tl/expected.hpp>
#include <utility>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto ALLOWLIST_PATH = std::string_view{"licenses/allowlist.txt"};
constexpr auto TEST_ALLOWLIST_PATH =
    std::string_view{"licenses/allowlist-test.txt"};
constexpr auto RECORDS_PATH = std::string_view{"licenses/third-party.txt"};
constexpr auto NOTICES_PATH = std::string_view{"docs/THIRD-PARTY-NOTICES.md"};
constexpr auto NOTICE_HEADING_PREFIX = std::string_view{"## "};
constexpr auto GRAPH_PATH = std::string_view{"licenses/conan-graph.txt"};
constexpr auto LICENSES_PREFIX = std::string_view{"licenses/"};
constexpr auto LICENSE_TEXT_SUFFIX = std::string_view{".txt"};
constexpr auto LICENSE_REF_PREFIX = std::string_view{"LicenseRef-"};
constexpr auto CONANFILE_PY_PATH = std::string_view{"conanfile.py"};
constexpr auto CONANFILE_TXT_PATH = std::string_view{"conanfile.txt"};
constexpr auto CARGO_LOCK_PATH = std::string_view{"bindings/rust/Cargo.lock"};
constexpr auto PROFILES_PREFIX = std::string_view{"conan/profiles/"};
constexpr auto DATA_PREFIX = std::string_view{"tests/data/"};
constexpr auto CONAN_LOCATION = std::string_view{"conan"};
constexpr auto TOOL_PREFIX = std::string_view{"tool:"};
constexpr auto RECORD_FIELD_COUNT = std::size_t{6};
constexpr auto RECORD_SHAPE_MESSAGE =
    std::string_view{"record needs six non-empty fields: name | version | "
                     "license | use | location | source"};
constexpr auto RECORD_SEPARATOR = std::string_view{"|"};
constexpr auto LINE_SEPARATOR = std::string_view{"\n"};
constexpr auto WORD_SEPARATOR = std::string_view{" "};
constexpr auto AND_SEPARATOR = std::string_view{" AND "};
constexpr auto HTTPS_PREFIX = std::string_view{"https://"};
constexpr auto USE_LINK = std::string_view{"link"};
constexpr auto USE_BUILD = std::string_view{"build"};
constexpr auto USE_TEST = std::string_view{"test"};
constexpr auto USE_DATA = std::string_view{"data"};
constexpr auto USE_VALUES =
    std::array<std::string_view, 4>{USE_LINK, USE_BUILD, USE_TEST, USE_DATA};
constexpr auto BUILD_TYPES =
    std::array<std::string_view, 2>{"Debug", "Release"};
constexpr auto REQUIRES_SECTION = std::string_view{"[requires]"};
constexpr auto TEST_REQUIRES_SECTION = std::string_view{"[test_requires]"};
constexpr auto CARGO_PACKAGE = std::string_view{"[[package]]"};
constexpr auto CARGO_NAME_PREFIX = std::string_view{"name = \""};
constexpr auto CARGO_VERSION_PREFIX = std::string_view{"version = \""};
constexpr auto CARGO_SOURCE_PREFIX = std::string_view{"source = "};
constexpr auto SELF_NAME = std::string_view{"self"};
constexpr auto REQUIRES_NAME = std::string_view{"requires"};
constexpr auto TEST_REQUIRES_NAME = std::string_view{"test_requires"};
constexpr auto TOOL_REQUIRES_NAME = std::string_view{"tool_requires"};
constexpr auto PIN_MESSAGE = std::string_view{"requirement needs name/version"};
constexpr auto CALL_LITERAL_SUFFIX =
    std::string_view{" argument must be one plain string literal"};
constexpr auto CALL_PARENTHESES_SUFFIX =
    std::string_view{" must be called with parentheses"};
constexpr auto CALL_CLOSE_SUFFIX = std::string_view{
    " call is not closed: missing parenthesis or unterminated string"};
constexpr auto STRING_MESSAGE =
    std::string_view{"unterminated string literal in conanfile.py"};
constexpr auto TEST_ONLY_MESSAGE =
    std::string_view{"is accepted only in records with use test or data"};

template <typename Names>
bool contains(const Names& names, std::string_view text)
{
  return std::ranges::find(names, text) != names.end();
}

std::string trimmed(std::string_view text)
{
  const auto first = text.find_first_not_of(" \t\r");
  if (first == std::string_view::npos) {
    return {};
  }
  const auto last = text.find_last_not_of(" \t\r");
  return std::string{text.substr(first, last - first + 1)};
}

std::string_view stripped(std::string_view text)
{
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    return {};
  }
  const auto last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

std::vector<std::string> splitOn(std::string_view text,
                                 std::string_view separator)
{
  auto parts = std::vector<std::string>{};
  auto start = std::size_t{0};
  while (true) {
    const auto found = text.find(separator, start);
    if (found == std::string_view::npos) {
      parts.emplace_back(text.substr(start));
      return parts;
    }
    parts.emplace_back(text.substr(start, found - start));
    start = found + separator.size();
  }
}

struct Line
{
  std::size_t number = 0;
  std::string text;
};

std::vector<Line> linesOf(std::string_view text)
{
  auto lines = std::vector<Line>{};
  auto number = std::size_t{0};
  for (const auto& piece : splitOn(text, LINE_SEPARATOR)) {
    ++number;
    auto line = trimmed(piece);
    if (!line.empty()) {
      lines.push_back(Line{.number = number, .text = std::move(line)});
    }
  }
  return lines;
}

struct Pin
{
  std::size_t line = 0;
  std::string name;
  std::string version;
};

std::optional<Pin> parsePin(std::string_view reference)
{
  const auto slash = reference.find('/');
  if (slash == std::string_view::npos || slash == 0 ||
      slash + 1 == reference.size()) {
    return std::nullopt;
  }
  return Pin{.line = 0,
             .name = std::string{reference.substr(0, slash)},
             .version = std::string{reference.substr(slash + 1)}};
}

std::string quotedValue(std::string_view line)
{
  const auto first = line.find('"');
  const auto last = line.rfind('"');
  if (first == std::string_view::npos || last <= first) {
    return {};
  }
  return std::string{line.substr(first + 1, last - first - 1)};
}

std::size_t lineAt(std::string_view text, std::size_t position)
{
  return 1 + static_cast<std::size_t>(
                 std::ranges::count(text.substr(0, position), '\n'));
}

bool isIdentifierStart(char current)
{
  return (current >= 'a' && current <= 'z') ||
         (current >= 'A' && current <= 'Z') || current == '_';
}

bool isIdentifierChar(char current)
{
  return isIdentifierStart(current) || (current >= '0' && current <= '9');
}

std::string_view readIdentifier(std::string_view text, std::size_t& index)
{
  const auto start = index;
  while (index < text.size() && isIdentifierChar(text[index])) {
    ++index;
  }
  return text.substr(start, index - start);
}

std::size_t skipComment(std::string_view text, std::size_t index)
{
  while (index < text.size() && text[index] != '\n') {
    ++index;
  }
  return index;
}

std::size_t skipString(std::string_view text, std::size_t start)
{
  const auto quote = text[start];
  const auto marker = std::string(3, quote);
  if (text.substr(start, 3) == marker) {
    auto index = start + 3;
    while (index < text.size()) {
      if (text[index] == '\\') {
        index += 2;
      }
      else if (text.substr(index, 3) == marker) {
        return index + 3;
      }
      else {
        ++index;
      }
    }
    return std::string_view::npos;
  }
  auto index = start + 1;
  while (index < text.size()) {
    if (text[index] == '\\') {
      index += 2;
    }
    else if (text[index] == quote) {
      return index + 1;
    }
    else if (text[index] == '\n') {
      return std::string_view::npos;
    }
    else {
      ++index;
    }
  }
  return std::string_view::npos;
}

std::size_t findClosingParenthesis(std::string_view text, std::size_t from)
{
  auto depth = std::size_t{1};
  auto index = from;
  while (index < text.size()) {
    const auto current = text[index];
    if (current == '#') {
      index = skipComment(text, index);
      continue;
    }
    if (current == '"' || current == '\'') {
      index = skipString(text, index);
      if (index == std::string_view::npos) {
        return std::string_view::npos;
      }
      continue;
    }
    if (current == '(') {
      ++depth;
    }
    else if (current == ')') {
      --depth;
      if (depth == 0) {
        return index;
      }
    }
    ++index;
  }
  return std::string_view::npos;
}

std::optional<std::string> plainLiteral(std::string_view argument)
{
  const auto text = stripped(argument);
  if (text.size() < 2 || (text.front() != '"' && text.front() != '\'')) {
    return std::nullopt;
  }
  const auto close = text.find(text.front(), 1);
  if (close == std::string_view::npos ||
      text.find('\\') != std::string_view::npos ||
      !stripped(text.substr(close + 1)).empty()) {
    return std::nullopt;
  }
  return std::string{text.substr(1, close - 1)};
}

struct Record
{
  std::size_t line = 0;
  std::string name;
  std::string version;
  std::string license;
  std::string use;
  std::string location;
  std::string source;
};

struct GraphLine
{
  std::size_t line = 0;
  std::string profile;
  std::string buildType;
  std::vector<Pin> pins;
  std::vector<Pin> tools;
};

struct Locked
{
  std::string location;
  std::string source;
  Pin pin;
};

struct Requirement
{
  std::string path;
  Pin pin;
  bool tool = false;
};

struct RequiresCallSpec
{
  std::string_view text;
  std::size_t start;
  std::size_t afterName;
  std::string_view call;
};

class LicenseChecker
{
public:
  explicit LicenseChecker(std::filesystem::path root) : root_{std::move(root)}
  {
  }

  Result<std::vector<Violation>> run()
  {
    const auto allowlist = readFile(root_ / ALLOWLIST_PATH);
    if (!allowlist) {
      return tl::unexpected<Error>{allowlist.error()};
    }
    const auto testAllowlist = readFile(root_ / TEST_ALLOWLIST_PATH);
    if (!testAllowlist) {
      return tl::unexpected<Error>{testAllowlist.error()};
    }
    const auto notices = readFile(root_ / NOTICES_PATH);
    if (!notices) {
      return tl::unexpected<Error>{notices.error()};
    }
    const auto records = readFile(root_ / RECORDS_PATH);
    if (!records) {
      return tl::unexpected<Error>{records.error()};
    }
    const auto graph = readFile(root_ / GRAPH_PATH);
    if (!graph) {
      return tl::unexpected<Error>{graph.error()};
    }
    const auto conanfile = readFile(root_ / CONANFILE_PY_PATH);
    if (!conanfile) {
      return tl::unexpected<Error>{conanfile.error()};
    }
    const auto files = listFiles(root_);
    if (!files) {
      return tl::unexpected<Error>{files.error()};
    }
    files_ = *files;
    for (const auto& line : linesOf(*allowlist)) {
      allowlist_.insert(line.text);
    }
    for (const auto& line : linesOf(*testAllowlist)) {
      testAllowlist_.insert(line.text);
    }
    readNotices(linesOf(*notices));
    readRecords(linesOf(*records));
    readGraph(linesOf(*graph));
    readConanfilePy(*conanfile);
    auto ec = std::error_code{};
    if (std::filesystem::exists(root_ / CONANFILE_TXT_PATH, ec)) {
      const auto conanfileTxt = readFile(root_ / CONANFILE_TXT_PATH);
      if (!conanfileTxt) {
        return tl::unexpected<Error>{conanfileTxt.error()};
      }
      readConanfileTxt(linesOf(*conanfileTxt));
    }
    if (std::filesystem::exists(root_ / CARGO_LOCK_PATH, ec)) {
      const auto cargo = readFile(root_ / CARGO_LOCK_PATH);
      if (!cargo) {
        return tl::unexpected<Error>{cargo.error()};
      }
      readCargoLock(linesOf(*cargo));
    }
    for (const auto& record : records_) {
      checkRecord(record);
    }
    checkDirect();
    checkProfiles();
    checkLocked();
    checkDataCoverage();
    return std::move(violations_);
  }

private:
  void add(Violation violation) { violations_.push_back(std::move(violation)); }

  void addConanfilePy(std::size_t line, std::string_view message)
  {
    add(Violation{.path = std::string{CONANFILE_PY_PATH},
                  .line = line,
                  .message = std::string{message}});
  }

  void readRecords(const std::vector<Line>& lines)
  {
    for (const auto& line : lines) {
      auto fields = splitOn(line.text, RECORD_SEPARATOR);
      for (auto& field : fields) {
        field = trimmed(field);
      }
      if (fields.size() != RECORD_FIELD_COUNT ||
          std::ranges::any_of(fields, [](const std::string& field) {
            return field.empty();
          })) {
        add(Violation{.path = std::string{RECORDS_PATH},
                      .line = line.number,
                      .message = std::string{RECORD_SHAPE_MESSAGE}});
        continue;
      }
      records_.push_back(Record{.line = line.number,
                                .name = fields[0],
                                .version = fields[1],
                                .license = fields[2],
                                .use = fields[3],
                                .location = fields[4],
                                .source = fields[5]});
    }
  }

  void readNotices(const std::vector<Line>& lines)
  {
    for (const auto& line : lines) {
      if (startsWith(line.text, NOTICE_HEADING_PREFIX)) {
        headings_.insert(
            trimmed(line.text.substr(NOTICE_HEADING_PREFIX.size())));
      }
    }
  }

  void checkRecord(const Record& record)
  {
    if (record.use == USE_LINK && !headings_.contains(record.name)) {
      add(Violation{.path = std::string{RECORDS_PATH},
                    .line = record.line,
                    .message = record.name + ": " + std::string{NOTICES_PATH} +
                               " has no heading " +
                               std::string{NOTICE_HEADING_PREFIX} +
                               record.name});
    }
    if (!contains(USE_VALUES, record.use)) {
      add(Violation{.path = std::string{RECORDS_PATH},
                    .line = record.line,
                    .message = record.name +
                               ": use must be link, build, test or data"});
    }
    for (const auto& term : splitOn(record.license, AND_SEPARATOR)) {
      checkTerm(record, trimmed(term));
    }
    if (!startsWith(record.source, HTTPS_PREFIX)) {
      add(Violation{.path = std::string{RECORDS_PATH},
                    .line = record.line,
                    .message = record.name + ": source must be an https URL"});
    }
    auto ec = std::error_code{};
    if (record.location != CONAN_LOCATION &&
        !std::filesystem::exists(root_ / record.location, ec)) {
      add(Violation{.path = std::string{RECORDS_PATH},
                    .line = record.line,
                    .message = record.name + ": location does not exist: " +
                               record.location});
    }
  }

  void checkTerm(const Record& record, const std::string& license)
  {
    if (allowlist_.contains(license)) {
      checkLicenseText(record, license);
      return;
    }
    if (!testAllowlist_.contains(license)) {
      add(Violation{.path = std::string{RECORDS_PATH},
                    .line = record.line,
                    .message = record.name + ": license " + license +
                               " is not in the allowlist"});
      return;
    }
    if (record.use != USE_TEST && record.use != USE_DATA) {
      add(Violation{.path = std::string{RECORDS_PATH},
                    .line = record.line,
                    .message = record.name + ": license " + license + " " +
                               std::string{TEST_ONLY_MESSAGE}});
    }
  }

  void checkLicenseText(const Record& record, const std::string& license)
  {
    if (!startsWith(license, LICENSE_REF_PREFIX)) {
      return;
    }
    const auto text = std::string{LICENSES_PREFIX} + license +
                      std::string{LICENSE_TEXT_SUFFIX};
    auto ec = std::error_code{};
    if (!std::filesystem::exists(root_ / text, ec)) {
      add(Violation{.path = std::string{RECORDS_PATH},
                    .line = record.line,
                    .message = record.name + ": license text " + text +
                               " is missing"});
    }
  }

  void readGraph(const std::vector<Line>& lines)
  {
    for (const auto& line : lines) {
      auto tokens = splitOn(line.text, WORD_SEPARATOR);
      std::erase_if(tokens,
                    [](const std::string& token) { return token.empty(); });
      if (tokens.size() < 3 || !contains(BUILD_TYPES, tokens[1])) {
        add(Violation{.path = std::string{GRAPH_PATH},
                      .line = line.number,
                      .message = "graph line needs a profile, Debug or "
                                 "Release, and name/version pairs"});
        continue;
      }
      auto entry = GraphLine{.line = line.number,
                             .profile = tokens[0],
                             .buildType = tokens[1],
                             .pins = {},
                             .tools = {}};
      for (auto index = std::size_t{2}; index < tokens.size(); ++index) {
        if (startsWith(tokens[index], TOOL_PREFIX)) {
          const auto tool = parsePin(tokens[index].substr(TOOL_PREFIX.size()));
          if (!tool) {
            add(Violation{.path = std::string{GRAPH_PATH},
                          .line = line.number,
                          .message = tokens[index] + " is not name/version"});
          }
          else {
            entry.tools.push_back(*tool);
          }
          continue;
        }
        auto pin = parsePin(tokens[index]);
        if (!pin) {
          add(Violation{.path = std::string{GRAPH_PATH},
                        .line = line.number,
                        .message = tokens[index] + " is not name/version"});
          continue;
        }
        pin->line = line.number;
        if (!conanLocked(*pin)) {
          locked_.push_back(Locked{.location = std::string{CONAN_LOCATION},
                                   .source = std::string{GRAPH_PATH},
                                   .pin = *pin});
        }
        entry.pins.push_back(*pin);
      }
      graph_.push_back(std::move(entry));
    }
  }

  void readConanfilePy(std::string_view text)
  {
    auto index = std::size_t{0};
    while (index < text.size()) {
      const auto current = text[index];
      if (current == '#') {
        index = skipComment(text, index);
      }
      else if (current == '"' || current == '\'') {
        const auto end = skipString(text, index);
        if (end == std::string_view::npos) {
          addConanfilePy(lineAt(text, index), STRING_MESSAGE);
          return;
        }
        index = end;
      }
      else if (isIdentifierStart(current)) {
        const auto start = index;
        const auto name = readIdentifier(text, index);
        if (name != SELF_NAME || index >= text.size() || text[index] != '.') {
          continue;
        }
        ++index;
        const auto attribute = readIdentifier(text, index);
        if (attribute == REQUIRES_NAME || attribute == TEST_REQUIRES_NAME ||
            attribute == TOOL_REQUIRES_NAME) {
          index = readRequiresCall(RequiresCallSpec{.text = text,
                                                    .start = start,
                                                    .afterName = index,
                                                    .call = attribute});
        }
      }
      else {
        ++index;
      }
    }
  }

  std::size_t readRequiresCall(RequiresCallSpec spec)
  {
    const auto line = lineAt(spec.text, spec.start);
    const auto callName = std::string{SELF_NAME} + "." + std::string{spec.call};
    auto open = spec.afterName;
    while (open < spec.text.size() &&
           (spec.text[open] == ' ' || spec.text[open] == '\t')) {
      ++open;
    }
    if (open >= spec.text.size() || spec.text[open] != '(') {
      addConanfilePy(line, callName + std::string{CALL_PARENTHESES_SUFFIX});
      return spec.afterName;
    }
    const auto close = findClosingParenthesis(spec.text, open + 1);
    if (close == std::string_view::npos) {
      addConanfilePy(line, callName + std::string{CALL_CLOSE_SUFFIX});
      return spec.text.size();
    }
    const auto literal =
        plainLiteral(spec.text.substr(open + 1, close - open - 1));
    if (!literal) {
      addConanfilePy(line, callName + std::string{CALL_LITERAL_SUFFIX});
      return close + 1;
    }
    auto pin = parsePin(*literal);
    if (!pin) {
      addConanfilePy(line, PIN_MESSAGE);
      return close + 1;
    }
    pin->line = line;
    direct_.push_back(Requirement{.path = std::string{CONANFILE_PY_PATH},
                                  .pin = *pin,
                                  .tool = spec.call == TOOL_REQUIRES_NAME});
    return close + 1;
  }

  void readConanfileTxt(const std::vector<Line>& lines)
  {
    auto section = std::string{};
    for (const auto& line : lines) {
      if (line.text.front() == '[') {
        section = line.text;
        continue;
      }
      if (section != REQUIRES_SECTION && section != TEST_REQUIRES_SECTION) {
        continue;
      }
      auto pin = parsePin(line.text);
      if (!pin) {
        add(Violation{.path = std::string{CONANFILE_TXT_PATH},
                      .line = line.number,
                      .message = "requirement needs name/version"});
        continue;
      }
      pin->line = line.number;
      direct_.push_back(
          Requirement{.path = std::string{CONANFILE_TXT_PATH}, .pin = *pin});
    }
  }

  void readCargoLock(const std::vector<Line>& lines)
  {
    auto current = Pin{};
    auto hasSource = false;
    const auto flush = [this, &current, &hasSource] {
      if (hasSource) {
        locked_.push_back(Locked{.location = std::string{CARGO_LOCK_PATH},
                                 .source = std::string{CARGO_LOCK_PATH},
                                 .pin = current});
      }
      current = Pin{};
      hasSource = false;
    };
    for (const auto& line : lines) {
      if (line.text == CARGO_PACKAGE) {
        flush();
      }
      else if (startsWith(line.text, CARGO_NAME_PREFIX)) {
        current.line = line.number;
        current.name = quotedValue(line.text);
      }
      else if (startsWith(line.text, CARGO_VERSION_PREFIX)) {
        current.version = quotedValue(line.text);
      }
      else if (startsWith(line.text, CARGO_SOURCE_PREFIX)) {
        hasSource = true;
      }
    }
    flush();
  }

  bool conanLocked(const Pin& wanted) const
  {
    return std::ranges::any_of(locked_, [&wanted](const Locked& entry) {
      return entry.location == CONAN_LOCATION &&
             entry.pin.name == wanted.name &&
             entry.pin.version == wanted.version;
    });
  }

  bool graphHas(const Pin& wanted, bool tool) const
  {
    return std::ranges::any_of(graph_, [&](const GraphLine& entry) {
      const auto& pins = tool ? entry.tools : entry.pins;
      return std::ranges::any_of(pins, [&wanted](const Pin& pin) {
        return pin.name == wanted.name && pin.version == wanted.version;
      });
    });
  }

  void checkDirect()
  {
    for (const auto& requirement : direct_) {
      if (!graphHas(requirement.pin, requirement.tool)) {
        const auto pin = requirement.pin.name + "/" + requirement.pin.version;
        auto message =
            std::string{requirement.tool ? "tool_requires " : "requires "};
        message += pin;
        message += ", which conan-graph.txt does not list";
        if (requirement.tool) {
          message += " as tool:";
          message += pin;
        }
        add(Violation{.path = requirement.path,
                      .line = requirement.pin.line,
                      .message = message});
      }
    }
  }

  bool graphHasProfile(const std::string& profile,
                       std::string_view buildType) const
  {
    return std::ranges::any_of(graph_, [&](const GraphLine& entry) {
      return entry.profile == profile && entry.buildType == buildType;
    });
  }

  void checkProfiles()
  {
    for (const auto& file : files_) {
      if (!startsWith(file, PROFILES_PREFIX)) {
        continue;
      }
      const auto profile = file.substr(PROFILES_PREFIX.size());
      for (const auto buildType : BUILD_TYPES) {
        if (!graphHasProfile(profile, buildType)) {
          add(Violation{.path = std::string{GRAPH_PATH},
                        .line = 0,
                        .message = "no " + std::string{buildType} +
                                   " graph for profile " + profile});
        }
      }
    }
  }

  void checkLocked()
  {
    for (const auto& locked : locked_) {
      auto named = false;
      auto matching = false;
      for (const auto& record : records_) {
        if (record.location == locked.location &&
            record.name == locked.pin.name) {
          named = true;
          matching = matching || record.version == locked.pin.version;
        }
      }
      const auto label = locked.pin.name + "/" + locked.pin.version;
      if (!named) {
        add(Violation{.path = locked.source,
                      .line = locked.pin.line,
                      .message = label +
                                 " has no record in licenses/third-party.txt"});
      }
      else if (!matching) {
        add(Violation{.path = locked.source,
                      .line = locked.pin.line,
                      .message = "no record of " + label +
                                 " (the records name another version)"});
      }
    }
    for (const auto& record : records_) {
      if (record.location != CONAN_LOCATION &&
          record.location != CARGO_LOCK_PATH) {
        continue;
      }
      const auto locked =
          std::ranges::any_of(locked_, [&record](const Locked& entry) {
            return entry.location == record.location &&
                   entry.pin.name == record.name;
          });
      if (!locked) {
        add(Violation{.path = std::string{RECORDS_PATH},
                      .line = record.line,
                      .message = record.name + " is not in " +
                                 sourceOf(record.location)});
      }
    }
  }

  static std::string sourceOf(std::string_view location)
  {
    return location == CONAN_LOCATION ? std::string{GRAPH_PATH}
                                      : std::string{CARGO_LOCK_PATH};
  }

  bool isCovered(const std::string& file) const
  {
    return std::ranges::any_of(records_, [&file](const Record& record) {
      return file == record.location || startsWith(file, record.location + "/");
    });
  }

  void checkDataCoverage()
  {
    for (const auto& file : files_) {
      if (startsWith(file, DATA_PREFIX) && !isCovered(file)) {
        add(Violation{.path = file,
                      .line = 0,
                      .message = "data file has no record in "
                                 "licenses/third-party.txt"});
      }
    }
  }

  std::filesystem::path root_;
  std::set<std::string, std::less<>> allowlist_;
  std::set<std::string, std::less<>> testAllowlist_;
  std::set<std::string, std::less<>> headings_;
  std::vector<std::string> files_;
  std::vector<Record> records_;
  std::vector<GraphLine> graph_;
  std::vector<Requirement> direct_;
  std::vector<Locked> locked_;
  std::vector<Violation> violations_;
};
}

Result<std::vector<Violation>> checkLicenses(const std::filesystem::path& root)
{
  return LicenseChecker{root}.run();
}
}
