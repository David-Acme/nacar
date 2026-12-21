#include "cli/cli-errors.hxx"
#include "cli/manifest.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace
{
using nacar::cli::Manifest;
using nacar::cli::ManifestIssues;
using nacar::cli::parseManifest;
using nacar::cli::PluginOptions;
using nacar::cli_errors::INVALID_EDITION;
using nacar::cli_errors::INVALID_ID;
using nacar::cli_errors::INVALID_IOS_VERSION;
using nacar::cli_errors::INVALID_VERSION;
using nacar::cli_errors::MISSING_KEY;

constexpr std::string_view SECTION_24_3 = R"toml(
[app]
name = "argus-lite"
id = "dev.argus.lite"
version = "0.1.0"
edition = "2027"
theme = "src/shared/theme/ArgusTheme.nac"

[rules]
tokens = "strict"
comments = "forbid"
previews = "required"
accessibility = "strict"

[[rules.imports]]
from = "src/feature/*"
allow = ["src/shared/**", "nacar"]

[plugins]
sqlite = true
http = { pin = "certs/argus-ca.pem" }
icons = "phosphor"
charts = true
notifications = { usage = "Para avisarte de eventos en tu casa" }

[platforms.android]
min-sdk = 29

[platforms.ios]
min-version = "16.0"
)toml";

constexpr std::string_view MINIMAL = R"toml(
[app]
name = "app"
id = "dev.example.app"
version = "1.2.3"
)toml";

ManifestIssues issuesOf(std::string_view text)
{
  auto result = parseManifest(text);
  REQUIRE(!(result.has_value()));
  return result.error();
}

std::string appTable(std::string_view name, std::string_view id,
                     std::string_view version)
{
  return std::string{"[app]\nname = "} + std::string{name} +
         "\nid = " + std::string{id} + "\nversion = " + std::string{version} +
         "\n";
}

bool hasIssue(const ManifestIssues& issues, std::string_view path,
              const nacar::ErrorDefinition& definition)
{
  for (const auto& issue : issues) {
    if (issue.path == path && issue.definition == &definition) {
      return true;
    }
  }
  return false;
}
}

TEST_CASE("the section 24.3 example parses into the typed manifest")
{
  const auto result = parseManifest(SECTION_24_3);
  REQUIRE(result.has_value());
  const auto& manifest = *result;
  CHECK(manifest.app.name == "argus-lite");
  CHECK(manifest.app.id == "dev.argus.lite");
  CHECK(manifest.app.version == "0.1.0");
  const auto edition = manifest.app.edition;
  const auto theme = manifest.app.theme;
  if (!edition || !theme) {
    FAIL("edition and theme are present in the example");
    return;
  }
  CHECK(*edition == "2027");
  CHECK(*theme == "src/shared/theme/ArgusTheme.nac");
  REQUIRE(manifest.rules.imports.size() == 1);
  CHECK(manifest.rules.imports[0].from == "src/feature/*");
  CHECK(manifest.rules.imports[0].allow ==
        std::vector<std::string>{"src/shared/**", "nacar"});
  const auto android = manifest.platforms.android;
  const auto ios = manifest.platforms.ios;
  if (!android || !ios) {
    FAIL("platforms.android and platforms.ios are present in the example");
    return;
  }
  CHECK(android->minSdk == 29);
  CHECK(ios->minVersion == "16.0");
}

TEST_CASE("a manifest with only the required app keys is valid")
{
  const auto result = parseManifest(MINIMAL);
  REQUIRE(result.has_value());
  CHECK(!(result->app.edition.has_value()));
  CHECK(!(result->app.theme.has_value()));
  CHECK(result->rules.imports.empty());
  CHECK(result->plugins.empty());
  CHECK(!(result->platforms.android.has_value()));
  CHECK(!(result->platforms.ios.has_value()));
}

TEST_CASE("the rules default to the strict modes of section 4")
{
  const auto result = parseManifest(MINIMAL);
  REQUIRE(result.has_value());
  CHECK(result->rules.tokens == nacar::cli::TokenMode::strict);
  CHECK(result->rules.comments == nacar::cli::CommentMode::forbid);
  CHECK(result->rules.previews == nacar::cli::PreviewMode::required);
  CHECK(result->rules.accessibility == nacar::cli::AccessibilityMode::strict);
}

TEST_CASE("a missing app.name is reported with its path")
{
  const auto issues = issuesOf("[app]\nid = \"dev.example.app\"\n"
                               "version = \"1.0.0\"\n");
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.name", MISSING_KEY));
  CHECK(issues[0].line == 0);
}

TEST_CASE("a missing app.id is reported with its path")
{
  const auto issues = issuesOf("[app]\nname = \"app\"\nversion = \"1.0.0\"\n");
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.id", MISSING_KEY));
}

TEST_CASE("a missing app.version is reported with its path")
{
  const auto issues =
      issuesOf("[app]\nname = \"app\"\nid = \"dev.example.app\"\n");
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.version", MISSING_KEY));
}

TEST_CASE("a missing app table is reported once as app")
{
  const auto issues = issuesOf("[rules]\ntokens = \"strict\"\n");
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app", MISSING_KEY));
}

TEST_CASE("an empty app.name is reported as blank once")
{
  const auto issues =
      issuesOf(appTable("\"   \"", "\"dev.example.app\"", "\"1.2.3\""));
  REQUIRE(issues.size() == 1);
  CHECK(issues[0].path == "app.name");
  CHECK(issues[0].definition->code == "validate.blank");
}

TEST_CASE("an application id must be reverse-DNS with at least two segments")
{
  for (const auto* id : {"\"dev\"", "\"Dev.argus.lite\"", "\"dev..lite\"",
                         "\"1dev.app\"", "\"dev.app-x\"", "\"dev.app.\""}) {
    const auto issues = issuesOf(appTable("\"app\"", id, "\"1.0.0\""));
    REQUIRE(issues.size() == 1);
    CHECK(hasIssue(issues, "app.id", INVALID_ID));
  }
  const auto accepted = parseManifest(
      "[app]\nname = \"a\"\nid = \"dev.argus2.lite\"\nversion = \"1.0.0\"\n");
  CHECK(accepted.has_value());
}

TEST_CASE("app.version accepts the SemVer core form only")
{
  for (const auto* version :
       {"\"0.1\"", "\"01.0.0\"", "\"1.0.0-beta\"", "\"1.0.0+build\"",
        "\"v1.0.0\"", "\"1.0.0.0\"", "\"1.x.0\""}) {
    const auto issues = issuesOf(appTable("\"app\"", "\"dev.a.b\"", version));
    REQUIRE(issues.size() == 1);
    CHECK(hasIssue(issues, "app.version", INVALID_VERSION));
  }
  const auto accepted = parseManifest(
      "[app]\nname = \"a\"\nid = \"dev.a.b\"\nversion = \"10.0.12\"\n");
  CHECK(accepted.has_value());
}

TEST_CASE("app.edition is a four-digit year")
{
  for (const auto* edition : {"\"27\"", "\"20270\"", "\"202a\"", "\"\""}) {
    const auto issues =
        issuesOf(appTable("\"app\"", "\"dev.a.b\"", "\"1.0.0\"") +
                 "edition = " + edition + "\n");
    REQUIRE(issues.size() == 1);
    CHECK(hasIssue(issues, "app.edition", INVALID_EDITION));
  }
}

TEST_CASE("platforms.android.min-sdk below 29 is out of range")
{
  const auto issues = issuesOf("[app]\nname = \"a\"\nid = \"dev.a.b\"\n"
                               "version = \"1.0.0\"\n"
                               "[platforms.android]\nmin-sdk = 28\n");
  REQUIRE(issues.size() == 1);
  CHECK(issues[0].path == "platforms.android.min-sdk");
  CHECK(issues[0].definition->code == "validate.out-of-range");
  CHECK(issues[0].line == 6);
  CHECK(issues[0].column == 11);
}

TEST_CASE("platforms.android.min-sdk 29 and above is accepted")
{
  for (const auto* sdk : {"29", "30", "36"}) {
    const auto text = std::string{"[app]\nname = \"a\"\nid = \"dev.a.b\"\n"
                                  "version = \"1.0.0\"\n"
                                  "[platforms.android]\nmin-sdk = "} +
                      sdk + "\n";
    const auto result = parseManifest(text);
    REQUIRE(result.has_value());
    const auto android = result->platforms.android;
    if (!android) {
      FAIL("the android table is present");
      return;
    }
    CHECK(android->minSdk.has_value());
  }
}

TEST_CASE("platforms.ios.min-version below 16.0 or malformed is rejected")
{
  for (const auto* version : {"\"15.0\"", "\"15.9.9\"", "\"16\"", "\"16.\"",
                              "\"16.0.0.1\"", "\"a.b\"", "\"016.0\""}) {
    const auto issues =
        issuesOf(std::string{"[app]\nname = \"a\"\n"
                             "id = \"dev.a.b\"\n"
                             "version = \"1.0.0\"\n"
                             "[platforms.ios]\nmin-version = "} +
                 version + "\n");
    REQUIRE(issues.size() == 1);
    CHECK(hasIssue(issues, "platforms.ios.min-version", INVALID_IOS_VERSION));
  }
}

TEST_CASE("platforms.ios.min-version accepts 16.0, 16.0.1 and later majors")
{
  for (const auto* version :
       {"\"16.0\"", "\"16.0.1\"", "\"17.4\"", "\"100.1\""}) {
    const auto text = std::string{"[app]\nname = \"a\"\nid = \"dev.a.b\"\n"
                                  "version = \"1.0.0\"\n"
                                  "[platforms.ios]\nmin-version = "} +
                      version + "\n";
    CHECK(parseManifest(text).has_value());
  }
}

TEST_CASE("rules values outside their value sets are invalid values")
{
  const auto issues =
      issuesOf(std::string{MINIMAL} + "[rules]\ntokens = \"relaxed\"\n");
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "rules.tokens", nacar::cli_errors::INVALID_VALUE));
}

TEST_CASE("the rules imports keep their order and their allow list")
{
  const auto result =
      parseManifest(std::string{MINIMAL} + "[[rules.imports]]\nfrom = \"a/*\"\n"
                                           "allow = []\n"
                                           "[[rules.imports]]\nfrom = \"b/*\"\n"
                                           "allow = [\"c\"]\n");
  REQUIRE(result.has_value());
  REQUIRE(result->rules.imports.size() == 2);
  CHECK(result->rules.imports[0].from == "a/*");
  CHECK(result->rules.imports[0].allow.empty());
  CHECK(result->rules.imports[1].from == "b/*");
  CHECK(result->rules.imports[1].allow == std::vector<std::string>{"c"});
}

TEST_CASE("a plugin name must be lower-case with hyphens only")
{
  const auto issues =
      issuesOf(std::string{MINIMAL} + "[plugins]\nSqlite = true\n");
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "plugins.Sqlite",
                 nacar::cli_errors::INVALID_PLUGIN_NAME));
}

TEST_CASE("the three plugin value forms keep their type")
{
  const auto result = parseManifest(
      std::string{MINIMAL} + "[plugins]\nsqlite = true\n"
                             "icons = \"phosphor\"\n"
                             "notifications = { usage = \"Para avisarte\" }\n");
  REQUIRE(result.has_value());
  REQUIRE(result->plugins.size() == 3);
  const auto& plugins = result->plugins;
  const auto byName = [&plugins](std::string_view name) {
    for (const auto& plugin : plugins) {
      if (plugin.name == name) {
        return plugin.setting;
      }
    }
    return nacar::cli::PluginSetting{};
  };
  CHECK(std::get<bool>(byName("sqlite")) == true);
  CHECK(std::get<std::string>(byName("icons")) == "phosphor");
  const auto notifications = byName("notifications");
  const auto& options = std::get<PluginOptions>(notifications);
  REQUIRE(options.values.size() == 1);
  CHECK(options.values.at("usage") == "Para avisarte");
}

TEST_CASE("plugin names may contain digits and hyphens after the first letter")
{
  const auto result =
      parseManifest(std::string{MINIMAL} + "[plugins]\nsqlite3 = true\n"
                                           "my-plugin = true\n");
  REQUIRE(result.has_value());
  REQUIRE(result->plugins.size() == 2);
  CHECK(result->plugins[0].name == "my-plugin");
  CHECK(result->plugins[1].name == "sqlite3");
}

TEST_CASE("a plugin name must start with a lower-case letter")
{
  const auto issues = issuesOf(std::string{MINIMAL} +
                               "[plugins]\n1sqlite = true\n-sqlite = true\n");
  REQUIRE(issues.size() == 2);
  CHECK(hasIssue(issues, "plugins.1sqlite",
                 nacar::cli_errors::INVALID_PLUGIN_NAME));
  CHECK(hasIssue(issues, "plugins.-sqlite",
                 nacar::cli_errors::INVALID_PLUGIN_NAME));
}

TEST_CASE("an empty plugin name is an invalid plugin name")
{
  const auto issues =
      issuesOf(std::string{MINIMAL} + "[plugins]\n\"\" = true\n");
  REQUIRE(issues.size() == 1);
  CHECK(
      hasIssue(issues, "plugins.\"\"", nacar::cli_errors::INVALID_PLUGIN_NAME));
}

TEST_CASE("a boolean plugin set to false keeps the false value")
{
  const auto result =
      parseManifest(std::string{MINIMAL} + "[plugins]\nsqlite = false\n");
  REQUIRE(result.has_value());
  REQUIRE(result->plugins.size() == 1);
  CHECK_FALSE(std::get<bool>(result->plugins[0].setting));
}

TEST_CASE("an empty platforms.android table is valid with no min-sdk")
{
  const auto result =
      parseManifest(std::string{MINIMAL} + "[platforms.android]\n");
  REQUIRE(result.has_value());
  const auto android = result->platforms.android;
  REQUIRE(android.has_value());
  CHECK_FALSE(
      android.value_or(nacar::cli::AndroidSection{}).minSdk.has_value());
}

TEST_CASE("an iOS major version too large for 64 bits is still at least 16")
{
  const auto result = parseManifest(
      std::string{MINIMAL} +
      "[platforms.ios]\nmin-version = \"99999999999999999999999.0\"\n");
  CHECK(result.has_value());
}
