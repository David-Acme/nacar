#include "licenses-gate.hxx"

#include "file-tree.hxx"
#include "source-files.hxx"
#include "violation.hxx"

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
constexpr auto RECORDS_PATH = std::string_view{"licenses/third-party.txt"};
constexpr auto GRAPH_PATH = std::string_view{"licenses/conan-graph.txt"};
constexpr auto CONANFILE_PATH = std::string_view{"conanfile.txt"};
constexpr auto CARGO_LOCK_PATH = std::string_view{"tests/abi/rust/Cargo.lock"};
constexpr auto PROFILES_PREFIX = std::string_view{"conan/profiles/"};
constexpr auto DATA_PREFIX = std::string_view{"tests/data/"};
constexpr auto CONAN_LOCATION = std::string_view{"conan"};
constexpr auto RECORD_FIELD_COUNT = std::size_t{6};
constexpr auto RECORD_SHAPE_MESSAGE =
    std::string_view{"record needs six non-empty fields: name | version | "
                     "license | use | location | source"};
constexpr auto RECORD_SEPARATOR = std::string_view{"|"};
constexpr auto LINE_SEPARATOR = std::string_view{"\n"};
constexpr auto WORD_SEPARATOR = std::string_view{" "};
constexpr auto AND_SEPARATOR = std::string_view{" AND "};
constexpr auto HTTPS_PREFIX = std::string_view{"https://"};
constexpr auto USE_VALUES =
    std::array<std::string_view, 4>{"link", "build", "test", "data"};
constexpr auto BUILD_TYPES =
    std::array<std::string_view, 2>{"Debug", "Release"};
constexpr auto REQUIRES_SECTION = std::string_view{"[requires]"};
constexpr auto TEST_REQUIRES_SECTION = std::string_view{"[test_requires]"};
constexpr auto CARGO_PACKAGE = std::string_view{"[[package]]"};
constexpr auto CARGO_NAME_PREFIX = std::string_view{"name = \""};
constexpr auto CARGO_VERSION_PREFIX = std::string_view{"version = \""};
constexpr auto CARGO_SOURCE_PREFIX = std::string_view{"source = "};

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
};

struct Locked
{
  std::string location;
  std::string source;
  Pin pin;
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
    const auto records = readFile(root_ / RECORDS_PATH);
    if (!records) {
      return tl::unexpected<Error>{records.error()};
    }
    const auto graph = readFile(root_ / GRAPH_PATH);
    if (!graph) {
      return tl::unexpected<Error>{graph.error()};
    }
    const auto conanfile = readFile(root_ / CONANFILE_PATH);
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
    readRecords(linesOf(*records));
    readGraph(linesOf(*graph));
    readConanfile(linesOf(*conanfile));
    auto ec = std::error_code{};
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

  void checkRecord(const Record& record)
  {
    if (!contains(USE_VALUES, record.use)) {
      add(Violation{.path = std::string{RECORDS_PATH},
                    .line = record.line,
                    .message = record.name +
                               ": use must be link, build, test or data"});
    }
    for (const auto& term : splitOn(record.license, AND_SEPARATOR)) {
      const auto license = trimmed(term);
      if (!allowlist_.contains(license)) {
        add(Violation{.path = std::string{RECORDS_PATH},
                      .line = record.line,
                      .message = record.name + ": license " + license +
                                 " is not in the allowlist"});
      }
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
                             .pins = {}};
      for (auto index = std::size_t{2}; index < tokens.size(); ++index) {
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

  void readConanfile(const std::vector<Line>& lines)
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
        add(Violation{.path = std::string{CONANFILE_PATH},
                      .line = line.number,
                      .message = "requirement needs name/version"});
        continue;
      }
      pin->line = line.number;
      direct_.push_back(*pin);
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

  bool graphHas(const Pin& wanted) const
  {
    return std::ranges::any_of(graph_, [&wanted](const GraphLine& entry) {
      return std::ranges::any_of(entry.pins, [&wanted](const Pin& pin) {
        return pin.name == wanted.name && pin.version == wanted.version;
      });
    });
  }

  void checkDirect()
  {
    for (const auto& pin : direct_) {
      if (!graphHas(pin)) {
        add(Violation{.path = std::string{CONANFILE_PATH},
                      .line = pin.line,
                      .message = "requires " + pin.name + "/" + pin.version +
                                 ", which conan-graph.txt does not list"});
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
  std::vector<std::string> files_;
  std::vector<Record> records_;
  std::vector<GraphLine> graph_;
  std::vector<Pin> direct_;
  std::vector<Locked> locked_;
  std::vector<Violation> violations_;
};
}

Result<std::vector<Violation>> checkLicenses(const std::filesystem::path& root)
{
  return LicenseChecker{root}.run();
}
}
