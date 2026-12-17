#include "cli/manifest.hxx"

#include "cli/cli-errors.hxx"
#include "cli/manifest-rules.hxx"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/validate/rules.hxx>
#include <nacar/base/validate/validate.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <toml++/toml.hpp>
#include <utility>
#include <vector>

namespace nacar::cli
{
namespace
{
constexpr std::int64_t MIN_ANDROID_SDK = 29;
constexpr std::string_view STRICT = "strict";
constexpr std::string_view FORBID = "forbid";
constexpr std::string_view REQUIRED = "required";
constexpr std::string_view HEX_DIGITS = "0123456789ABCDEF";
constexpr unsigned char FIRST_PRINTABLE = 0x20;
constexpr unsigned char DELETE_CHARACTER = 0x7F;
constexpr unsigned HIGH_NIBBLE_SHIFT = 4U;
constexpr unsigned NIBBLE_MASK = 0x0FU;

bool isBareKeyCharacter(char value)
{
  return (value >= 'A' && value <= 'Z') || (value >= 'a' && value <= 'z') ||
         (value >= '0' && value <= '9') || value == '_' || value == '-';
}

std::string keySegment(std::string_view key)
{
  if (!key.empty() && std::ranges::all_of(key, isBareKeyCharacter)) {
    return std::string{key};
  }
  auto quoted = std::string{"\""};
  for (const char value : key) {
    const auto byte = static_cast<unsigned char>(value);
    if (value == '"' || value == '\\') {
      quoted += '\\';
      quoted += value;
    }
    else if (byte < FIRST_PRINTABLE || byte == DELETE_CHARACTER) {
      quoted += "\\u00";
      quoted += HEX_DIGITS[byte >> HIGH_NIBBLE_SHIFT];
      quoted += HEX_DIGITS[byte & NIBBLE_MASK];
    }
    else {
      quoted += value;
    }
  }
  quoted += '"';
  return quoted;
}

struct Position
{
  std::size_t line = 0;
  std::size_t column = 0;
};

Position toPosition(const toml::source_position& at)
{
  return Position{.line = static_cast<std::size_t>(at.line),
                  .column = static_cast<std::size_t>(at.column)};
}

class ManifestReader
{
public:
  void report(ManifestIssue issue) { issues_.push_back(std::move(issue)); }

  void remember(std::string path, Position at)
  {
    positions_.insert_or_assign(std::move(path), at);
  }

  bool reported(std::string_view path) const
  {
    return std::ranges::any_of(issues_, [path](const ManifestIssue& issue) {
      return issue.path == path;
    });
  }

  void reportValidation(const Error& failure)
  {
    for (const auto& failed : failure.fields) {
      if (reported(failed.field)) {
        continue;
      }
      const auto at = lookup(failed.field);
      report(ManifestIssue{.path = failed.field,
                           .definition = failed.rule,
                           .line = at.line,
                           .column = at.column});
    }
  }

  bool empty() const { return issues_.empty(); }

  ManifestIssues take() { return std::move(issues_); }

private:
  Position lookup(std::string_view path) const
  {
    const auto found = positions_.find(path);
    return found == positions_.end() ? Position{} : found->second;
  }

  ManifestIssues issues_;
  std::map<std::string, Position, std::less<>> positions_;
};

struct Section
{
  ManifestReader& reader;
  const toml::table& content;
  std::string prefix;

  std::string pathOf(std::string_view key) const
  {
    auto path = prefix.empty() ? std::string{} : prefix + '.';
    path += keySegment(key);
    return path;
  }

  const toml::node* find(std::string_view key) const
  {
    const auto* node = content.get(key);
    if (node != nullptr) {
      reader.remember(pathOf(key), toPosition(node->source().begin));
    }
    return node;
  }

  void reportMissing(std::string_view key) const
  {
    reader.report(ManifestIssue{.path = pathOf(key),
                                .definition = &cli_errors::MISSING_KEY});
  }

  void reportNode(std::string_view key, const ErrorDefinition& definition,
                  const toml::node& node) const
  {
    reportAt(pathOf(key), definition, node);
  }

  void reportAt(std::string path, const ErrorDefinition& definition,
                const toml::node& node) const
  {
    const auto at = toPosition(node.source().begin);
    reader.report(ManifestIssue{.path = std::move(path),
                                .definition = &definition,
                                .line = at.line,
                                .column = at.column});
  }

  std::optional<Section> subsection(std::string_view key, bool required) const
  {
    const auto* node = find(key);
    if (node == nullptr) {
      if (required) {
        reportMissing(key);
      }
      return std::nullopt;
    }
    if (const auto* table = node->as_table()) {
      return Section{.reader = reader,
                     .content = *table,
                     .prefix = pathOf(key)};
    }
    reportNode(key, cli_errors::WRONG_TYPE, *node);
    return std::nullopt;
  }

  std::optional<std::string> optionalText(std::string_view key) const
  {
    const auto* node = find(key);
    if (node == nullptr) {
      return std::nullopt;
    }
    if (const auto* text = node->as_string()) {
      return text->get();
    }
    reportNode(key, cli_errors::WRONG_TYPE, *node);
    return std::nullopt;
  }

  std::string requiredText(std::string_view key) const
  {
    const auto* node = find(key);
    if (node == nullptr) {
      reportMissing(key);
      return {};
    }
    if (const auto* text = node->as_string()) {
      return text->get();
    }
    reportNode(key, cli_errors::WRONG_TYPE, *node);
    return {};
  }

  std::optional<std::int64_t> optionalInteger(std::string_view key) const
  {
    const auto* node = find(key);
    if (node == nullptr) {
      return std::nullopt;
    }
    if (const auto* number = node->as_integer()) {
      return number->get();
    }
    reportNode(key, cli_errors::WRONG_TYPE, *node);
    return std::nullopt;
  }

  std::vector<std::string> requiredTexts(std::string_view key) const
  {
    const auto* node = find(key);
    if (node == nullptr) {
      reportMissing(key);
      return {};
    }
    const auto* list = node->as_array();
    if (list == nullptr) {
      reportNode(key, cli_errors::WRONG_TYPE, *node);
      return {};
    }
    auto texts = std::vector<std::string>{};
    for (const auto& element : *list) {
      const auto* text = element.as_string();
      if (text == nullptr) {
        reportNode(key, cli_errors::WRONG_TYPE, element);
        continue;
      }
      if (const auto* failure = notBlank().check(text->get())) {
        reportNode(key, *failure, element);
      }
      texts.push_back(text->get());
    }
    return texts;
  }

  bool accepts(std::string_view key, std::string_view expected) const
  {
    const auto* node = find(key);
    if (node == nullptr) {
      return true;
    }
    const auto* text = node->as_string();
    if (text == nullptr) {
      reportNode(key, cli_errors::WRONG_TYPE, *node);
      return false;
    }
    if (text->get() == expected) {
      return true;
    }
    reportNode(key, cli_errors::INVALID_VALUE, *node);
    return false;
  }

  std::optional<PluginSetting> pluginSetting(std::string_view name,
                                             const toml::node& node) const
  {
    if (const auto* flag = node.as_boolean()) {
      return PluginSetting{std::in_place_type<bool>, flag->get()};
    }
    if (const auto* text = node.as_string()) {
      return PluginSetting{std::in_place_type<std::string>, text->get()};
    }
    if (const auto* table = node.as_table()) {
      const auto nested =
          Section{.reader = reader, .content = *table, .prefix = pathOf(name)};
      auto settings = PluginOptions{};
      for (const auto& [key, value] : *table) {
        if (const auto* text = value.as_string()) {
          settings.values.emplace(std::string{key.str()}, text->get());
          continue;
        }
        nested.reportNode(key.str(), cli_errors::WRONG_TYPE, value);
      }
      return PluginSetting{std::in_place_type<PluginOptions>,
                           std::move(settings)};
    }
    reportNode(name, cli_errors::WRONG_TYPE, node);
    return std::nullopt;
  }

  void rejectUnknown(std::initializer_list<std::string_view> known) const
  {
    for (const auto& [key, node] : content) {
      if (std::ranges::find(known, key.str()) != known.end()) {
        continue;
      }
      const auto& definition = node.is_table() || node.is_array_of_tables()
                                   ? cli_errors::UNKNOWN_TABLE
                                   : cli_errors::UNKNOWN_KEY;
      const auto at = toPosition(key.source().begin);
      reader.report(ManifestIssue{.path = pathOf(key.str()),
                                  .definition = &definition,
                                  .line = at.line,
                                  .column = at.column});
    }
  }
};

void readApp(const Section& root, AppSection& app)
{
  const auto section = root.subsection("app", true);
  if (!section) {
    return;
  }
  app.name = section->requiredText("name");
  app.id = section->requiredText("id");
  app.version = section->requiredText("version");
  app.edition = section->optionalText("edition");
  app.theme = section->optionalText("theme");
  section->rejectUnknown({"name", "id", "version", "edition", "theme"});
  const auto checked =
      validate(app,
               field(FieldSpec{.name = "app.name", .member = &AppSection::name},
                     notBlank()),
               field(FieldSpec{.name = "app.id", .member = &AppSection::id},
                     reverseDns()),
               field(FieldSpec{.name = "app.version",
                               .member = &AppSection::version},
                     coreVersion()),
               field(FieldSpec{.name = "app.edition",
                               .member = &AppSection::edition},
                     editionYear()),
               field(FieldSpec{.name = "app.theme",
                               .member = &AppSection::theme},
                     notBlank()));
  if (!checked) {
    section->reader.reportValidation(checked.error());
  }
}

void readImports(const Section& rules, std::vector<RuleImport>& imports)
{
  const auto* node = rules.find("imports");
  if (node == nullptr) {
    return;
  }
  const auto* list = node->as_array();
  if (list == nullptr) {
    rules.reportNode("imports", cli_errors::WRONG_TYPE, *node);
    return;
  }
  for (auto index = std::size_t{0}; index < list->size(); ++index) {
    const auto path =
        rules.pathOf("imports") + "[" + std::to_string(index) + "]";
    const auto& element = (*list)[index];
    const auto* table = element.as_table();
    if (table == nullptr) {
      rules.reportAt(path, cli_errors::WRONG_TYPE, element);
      continue;
    }
    const auto entry =
        Section{.reader = rules.reader, .content = *table, .prefix = path};
    auto item = RuleImport{};
    item.from = entry.requiredText("from");
    item.allow = entry.requiredTexts("allow");
    entry.rejectUnknown({"from", "allow"});
    const auto fromPath = entry.pathOf("from");
    const auto checked =
        validate(item,
                 field(FieldSpec{.name = fromPath, .member = &RuleImport::from},
                       notBlank()));
    if (!checked) {
      entry.reader.reportValidation(checked.error());
    }
    imports.push_back(std::move(item));
  }
}

void readRules(const Section& root, RulesSection& rules)
{
  const auto section = root.subsection("rules", false);
  if (!section) {
    return;
  }
  if (section->accepts("tokens", STRICT)) {
    rules.tokens = TokenMode::strict;
  }
  if (section->accepts("comments", FORBID)) {
    rules.comments = CommentMode::forbid;
  }
  if (section->accepts("previews", REQUIRED)) {
    rules.previews = PreviewMode::required;
  }
  if (section->accepts("accessibility", STRICT)) {
    rules.accessibility = AccessibilityMode::strict;
  }
  readImports(*section, rules.imports);
  section->rejectUnknown(
      {"tokens", "comments", "previews", "accessibility", "imports"});
}

void readPlugins(const Section& root, std::vector<Plugin>& plugins)
{
  const auto section = root.subsection("plugins", false);
  if (!section) {
    return;
  }
  for (const auto& [key, node] : section->content) {
    const auto name = std::string{key.str()};
    if (const auto* failure = pluginName().check(name)) {
      section->reportNode(name, *failure, node);
    }
    if (auto setting = section->pluginSetting(name, node)) {
      plugins.push_back(Plugin{.name = name, .setting = std::move(*setting)});
    }
  }
}

void readPlatforms(const Section& root, PlatformsSection& platforms)
{
  const auto section = root.subsection("platforms", false);
  if (!section) {
    return;
  }
  if (const auto android = section->subsection("android", false)) {
    const auto platform =
        AndroidSection{.minSdk = android->optionalInteger("min-sdk")};
    android->rejectUnknown({"min-sdk"});
    const auto checked =
        validate(platform,
                 field(FieldSpec{.name = "platforms.android.min-sdk",
                                 .member = &AndroidSection::minSdk},
                       range(MIN_ANDROID_SDK,
                             std::numeric_limits<std::int64_t>::max())));
    if (!checked) {
      android->reader.reportValidation(checked.error());
    }
    platforms.android = platform;
  }
  if (const auto ios = section->subsection("ios", false)) {
    const auto platform =
        IosSection{.minVersion = ios->optionalText("min-version")};
    ios->rejectUnknown({"min-version"});
    const auto checked =
        validate(platform, field(FieldSpec{.name = "platforms.ios.min-version",
                                           .member = &IosSection::minVersion},
                                 iosVersion()));
    if (!checked) {
      ios->reader.reportValidation(checked.error());
    }
    platforms.ios = platform;
  }
  section->rejectUnknown({"android", "ios"});
}

void readRoot(const Section& root, Manifest& manifest)
{
  readApp(root, manifest.app);
  readRules(root, manifest.rules);
  readPlugins(root, manifest.plugins);
  readPlatforms(root, manifest.platforms);
  root.rejectUnknown({"app", "rules", "plugins", "platforms"});
}
}

ManifestResult parseManifest(std::string_view text)
{
  auto parsed = toml::parse(text);
  auto reader = ManifestReader{};
  if (!parsed) {
    const auto at = toPosition(parsed.error().source().begin);
    reader.report(ManifestIssue{.path = {},
                                .definition = &cli_errors::TOML_SYNTAX,
                                .line = at.line,
                                .column = at.column});
    return tl::unexpected<ManifestIssues>{reader.take()};
  }
  auto manifest = Manifest{};
  readRoot(Section{.reader = reader, .content = parsed.table(), .prefix = {}},
           manifest);
  if (!reader.empty()) {
    return tl::unexpected<ManifestIssues>{reader.take()};
  }
  return manifest;
}
}
