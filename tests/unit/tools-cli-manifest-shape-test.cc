#include "cli/cli-errors.hxx"
#include "cli/manifest.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/validate/validate-errors.hxx>
#include <string>
#include <string_view>

namespace
{
using nacar::cli::ManifestIssues;
using nacar::cli::parseManifest;
using nacar::cli_errors::INVALID_ID;
using nacar::cli_errors::INVALID_VERSION;
using nacar::cli_errors::TOML_SYNTAX;
using nacar::cli_errors::UNKNOWN_KEY;
using nacar::cli_errors::UNKNOWN_TABLE;
using nacar::cli_errors::WRONG_TYPE;

constexpr std::string_view APP = "[app]\nname = \"app\"\n"
                                 "id = \"dev.example.app\"\n"
                                 "version = \"1.2.3\"\n";

ManifestIssues issuesOf(std::string_view text)
{
  auto result = parseManifest(text);
  REQUIRE(!(result.has_value()));
  return result.error();
}

std::string withExtra(std::string_view extra)
{
  return std::string{APP} + std::string{extra};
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

TEST_CASE("an unknown key in app is an error with its position")
{
  const auto issues = issuesOf(withExtra("nme = \"x\"\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.nme", UNKNOWN_KEY));
  CHECK(issues[0].line == 5);
  CHECK(issues[0].column == 1);
}

TEST_CASE("an unknown top-level key is an error")
{
  const auto issues = issuesOf(std::string{"extra = 1\n"} + std::string{APP});
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "extra", UNKNOWN_KEY));
}

TEST_CASE("an empty unknown key is named by a quoted path")
{
  const auto issues = issuesOf(std::string{"'' = \"x\"\n"} + std::string{APP});
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "\"\"", UNKNOWN_KEY));
}

TEST_CASE("an unknown key with a dot stays distinct from a nested path")
{
  const auto issues = issuesOf(withExtra("\"n.me\" = \"x\"\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.\"n.me\"", UNKNOWN_KEY));
}

TEST_CASE("control characters and quotes in an unknown key are escaped")
{
  const auto issues = issuesOf(withExtra("\"a\\u001b[31m\\\"\\\\\" = \"x\"\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.\"a\\u001B[31m\\\"\\\\\"", UNKNOWN_KEY));
}

TEST_CASE("an unknown top-level table is an error")
{
  const auto issues = issuesOf(withExtra("\n[telemetry]\non = true\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "telemetry", UNKNOWN_TABLE));
}

TEST_CASE("an unknown platform table is an error")
{
  const auto issues = issuesOf(withExtra("\n[platforms.web]\nport = 80\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "platforms.web", UNKNOWN_TABLE));
}

TEST_CASE("an unknown key under platforms.android is an error")
{
  const auto issues = issuesOf(withExtra("\n[platforms.android]\nmin-sdk = 29\n"
                                         "target-sdk = 35\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "platforms.android.target-sdk", UNKNOWN_KEY));
}

TEST_CASE("an unknown key inside a rules import is an error")
{
  const auto issues = issuesOf(withExtra("\n[[rules.imports]]\nfrom = \"a\"\n"
                                         "allow = []\nto = \"b\"\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "rules.imports[0].to", UNKNOWN_KEY));
}

TEST_CASE("app.name with a non-string value is a wrong type")
{
  const auto issues = issuesOf("[app]\nname = 3\nid = \"dev.example.app\"\n"
                               "version = \"1.2.3\"\n");
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.name", WRONG_TYPE));
}

TEST_CASE("app.id and app.version with a non-string value are wrong types")
{
  const auto id = issuesOf("[app]\nname = \"a\"\nid = true\n"
                           "version = \"1.2.3\"\n");
  REQUIRE(id.size() == 1);
  CHECK(hasIssue(id, "app.id", WRONG_TYPE));
  const auto version = issuesOf("[app]\nname = \"a\"\nid = \"dev.a.b\"\n"
                                "version = 1.0\n");
  REQUIRE(version.size() == 1);
  CHECK(hasIssue(version, "app.version", WRONG_TYPE));
}

TEST_CASE("app.edition as an integer is a wrong type, not a bad year")
{
  const auto issues = issuesOf(withExtra("edition = 2027\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.edition", WRONG_TYPE));
}

TEST_CASE("app.theme as an array is a wrong type")
{
  const auto issues = issuesOf(withExtra("theme = []\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.theme", WRONG_TYPE));
}

TEST_CASE("a rules mode with a non-string value is a wrong type")
{
  const auto issues = issuesOf(withExtra("\n[rules]\ntokens = 1\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "rules.tokens", WRONG_TYPE));
}

TEST_CASE("rules.imports that is not an array of tables is a wrong type")
{
  const auto issues = issuesOf(withExtra("\n[rules]\nimports = 3\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "rules.imports", WRONG_TYPE));
}

TEST_CASE("an import with a non-string from is a wrong type once")
{
  const auto issues = issuesOf(withExtra("\n[[rules.imports]]\nfrom = 1\n"
                                         "allow = []\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "rules.imports[0].from", WRONG_TYPE));
}

TEST_CASE("an import with a non-array allow is a wrong type")
{
  const auto issues = issuesOf(withExtra("\n[[rules.imports]]\nfrom = \"a\"\n"
                                         "allow = \"x\"\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "rules.imports[0].allow", WRONG_TYPE));
}

TEST_CASE("an import with a non-string allow entry is a wrong type")
{
  const auto issues = issuesOf(withExtra("\n[[rules.imports]]\nfrom = \"a\"\n"
                                         "allow = [1]\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "rules.imports[0].allow", WRONG_TYPE));
}

TEST_CASE("an import without from or allow reports both keys missing")
{
  const auto issues = issuesOf(withExtra("\n[[rules.imports]]\n"));
  REQUIRE(issues.size() == 2);
  CHECK(hasIssue(issues, "rules.imports[0].from",
                 nacar::cli_errors::MISSING_KEY));
  CHECK(hasIssue(issues, "rules.imports[0].allow",
                 nacar::cli_errors::MISSING_KEY));
}

TEST_CASE("a plugin with an integer value is a wrong type")
{
  const auto issues = issuesOf(withExtra("\n[plugins]\nsqlite = 3\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "plugins.sqlite", WRONG_TYPE));
}

TEST_CASE("a plugin table with a non-string option is a wrong type")
{
  const auto issues = issuesOf(withExtra("\n[plugins]\nhttp = { pin = 3 }\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "plugins.http.pin", WRONG_TYPE));
}

TEST_CASE("platforms.android.min-sdk as a string is a wrong type once")
{
  const auto issues =
      issuesOf(withExtra("\n[platforms.android]\nmin-sdk = \"29\"\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "platforms.android.min-sdk", WRONG_TYPE));
}

TEST_CASE("platforms.ios.min-version as a float is a wrong type")
{
  const auto issues =
      issuesOf(withExtra("\n[platforms.ios]\nmin-version = 16.0\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "platforms.ios.min-version", WRONG_TYPE));
}

TEST_CASE("a table key given a scalar value is a wrong type")
{
  const auto app = issuesOf("app = 3\n");
  REQUIRE(app.size() == 1);
  CHECK(hasIssue(app, "app", WRONG_TYPE));
  const auto rules =
      issuesOf(std::string{"rules = \"strict\"\n"} + std::string{APP});
  REQUIRE(rules.size() == 1);
  CHECK(hasIssue(rules, "rules", WRONG_TYPE));
  const auto platforms =
      issuesOf(std::string{"platforms = 3\n"} + std::string{APP});
  REQUIRE(platforms.size() == 1);
  CHECK(hasIssue(platforms, "platforms", WRONG_TYPE));
  const auto android = issuesOf(withExtra("\n[platforms]\nandroid = 1\n"));
  REQUIRE(android.size() == 1);
  CHECK(hasIssue(android, "platforms.android", WRONG_TYPE));
}

TEST_CASE("a plugins value that is an array is a wrong type")
{
  const auto issues =
      issuesOf(std::string{"plugins = []\n"} + std::string{APP});
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "plugins", WRONG_TYPE));
}

TEST_CASE("a wrong-type app table does not also report its keys missing")
{
  const auto issues = issuesOf("app = \"x\"\n");
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app", WRONG_TYPE));
}

TEST_CASE("a TOML syntax error is reported with its line and column")
{
  const auto issues = issuesOf("[app]\nname = \"x\"\nid = \n");
  REQUIRE(issues.size() == 1);
  CHECK(issues[0].path.empty());
  CHECK(issues[0].definition == &TOML_SYNTAX);
  CHECK(issues[0].line == 3);
  CHECK(issues[0].column == 6);
}

TEST_CASE("a duplicate key is a TOML syntax error at the second definition")
{
  const auto issues = issuesOf("[app]\nname = \"a\"\nname = \"b\"\n");
  REQUIRE(issues.size() == 1);
  CHECK(issues[0].definition == &TOML_SYNTAX);
  CHECK(issues[0].line == 3);
}

TEST_CASE("several problems in one file are all reported")
{
  const auto issues = issuesOf("[app]\nname = \"a\"\nid = \"dev\"\n"
                               "version = \"1.0\"\nextra = 1\n"
                               "[platforms.android]\nmin-sdk = 28\n");
  REQUIRE(issues.size() == 4);
  CHECK(hasIssue(issues, "app.id", INVALID_ID));
  CHECK(hasIssue(issues, "app.version", INVALID_VERSION));
  CHECK(hasIssue(issues, "app.extra", UNKNOWN_KEY));
  CHECK(hasIssue(issues, "platforms.android.min-sdk",
                 nacar::validate_errors::OUT_OF_RANGE));
}

TEST_CASE("problems in different sections are each reported once")
{
  const auto issues = issuesOf("[app]\nname = 3\nid = \"dev\"\n"
                               "version = \"1.0.0\"\n"
                               "[plugins]\nsqlite = 3\n"
                               "[platforms.ios]\nmin-version = \"15.0\"\n");
  REQUIRE(issues.size() == 4);
  CHECK(hasIssue(issues, "app.name", WRONG_TYPE));
  CHECK(hasIssue(issues, "app.id", INVALID_ID));
  CHECK(hasIssue(issues, "plugins.sqlite", WRONG_TYPE));
  CHECK(hasIssue(issues, "platforms.ios.min-version",
                 nacar::cli_errors::INVALID_IOS_VERSION));
}

TEST_CASE("a table header whose key starts with an invalid character is a "
          "syntax error")
{
  for (const auto* text :
       {"[(pp]\nname = \"a\"\n", "[\nname = \"a\"\n", "[=x]\nname = \"a\"\n"}) {
    const auto issues = issuesOf(text);
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].definition == &TOML_SYNTAX);
    CHECK(issues[0].line == 1);
  }
}

TEST_CASE("an unknown key with a space is quoted and keeps the space")
{
  const auto issues = issuesOf(withExtra("\"a b\" = \"x\"\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.\"a b\"", UNKNOWN_KEY));
}

TEST_CASE("a DEL character in an unknown key is escaped as a unicode escape")
{
  const auto issues = issuesOf(withExtra("\"a\\u007f\" = \"x\"\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.\"a\\u007F\"", UNKNOWN_KEY));
}

TEST_CASE("underscores in an unknown key stay bare")
{
  const auto issues = issuesOf(withExtra("snake_case = 1\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.snake_case", UNKNOWN_KEY));
}

TEST_CASE("digits in an unknown key stay bare, including zero")
{
  const auto issues = issuesOf(withExtra("v0 = 1\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.v0", UNKNOWN_KEY));
}

TEST_CASE("upper-case letters in an unknown key stay bare")
{
  const auto issues = issuesOf(withExtra("Nme = 1\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "app.Nme", UNKNOWN_KEY));
}

TEST_CASE("an unknown array of tables is an unknown table")
{
  const auto issues = issuesOf(withExtra("\n[[telemetry]]\non = true\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "telemetry", UNKNOWN_TABLE));
}

TEST_CASE("a blank allow entry is a blank value at its position")
{
  const auto issues = issuesOf(withExtra("\n[[rules.imports]]\nfrom = \"a\"\n"
                                         "allow = [\"x\", \"  \"]\n"));
  REQUIRE(issues.size() == 1);
  CHECK(issues[0].path == "rules.imports[0].allow");
  CHECK(issues[0].definition->code == "validate.blank");
  CHECK(issues[0].line == 8);
  CHECK(issues[0].column == 15);
}

TEST_CASE("a non-string allow entry is a wrong type at its position")
{
  const auto issues = issuesOf(withExtra("\n[[rules.imports]]\nfrom = \"a\"\n"
                                         "allow = [1]\n"));
  REQUIRE(issues.size() == 1);
  CHECK(issues[0].path == "rules.imports[0].allow");
  CHECK(issues[0].definition == &WRONG_TYPE);
  CHECK(issues[0].line == 8);
  CHECK(issues[0].column == 10);
}

TEST_CASE("an import entry that is not a table is a wrong type at its index")
{
  const auto issues = issuesOf(withExtra("\n[rules]\nimports = [1]\n"));
  REQUIRE(issues.size() == 1);
  CHECK(hasIssue(issues, "rules.imports[0]", WRONG_TYPE));
}
