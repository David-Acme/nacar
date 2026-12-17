#include "cli-invoke.hxx"
#include "cli/cli-errors.hxx"
#include "cli/project-files.hxx"
#include "scratch-directory.hxx"
#if defined(NACAR_TEST_WINDOWS)
#include "junction.hxx"
#endif

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <nacar/base/json/json.hxx>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::cli::isLinkReparseTag;
using nacar::cli::MAX_SOURCE_FILE_BYTES;
using nacar::cli::MAX_SOURCE_FILES;
using nacar::test_support::invoke;
using nacar::test_support::ScratchDirectory;
using nacar::test_support::writeFile;

constexpr std::string_view VALID_MANIFEST = "[app]\nname = \"app\"\n"
                                            "id = \"dev.example.app\"\n"
                                            "version = \"1.2.3\"\n";
constexpr std::string_view VALID_SOURCE = "export component Holder {\n"
                                          "    in property enabled: bool\n"
                                          "    property total: length = 5dp\n"
                                          "}\n";
constexpr std::string_view CHECK_ERROR_SOURCE =
    "export component A {\n    property total: length = 5\n}\n";
constexpr std::size_t COMMENT_LINE_BYTES = 1024;
constexpr std::string_view PARSE_ERROR_SOURCE =
    "export component \xC3\x91 {\n}\n";

std::string sourceOfSize(std::size_t size)
{
  auto text = std::string{VALID_SOURCE};
  const auto line = "// " + std::string(COMMENT_LINE_BYTES, 'x') + "\n";
  while (text.size() + line.size() <= size) {
    text += line;
  }
  text.append(size - text.size(), ' ');
  return text;
}

std::string manifestPath(const ScratchDirectory& scratch)
{
  return (scratch.path() / "nacar.toml").string();
}

void writeProject(const ScratchDirectory& scratch)
{
  writeFile(scratch.path() / "nacar.toml", VALID_MANIFEST);
}

nacar::json::Document parseJson(const std::string& text)
{
  auto document = nacar::json::parse(text);
  REQUIRE(document.has_value());
  return std::move(*document);
}

std::string stringMember(const nacar::json::Value& value, std::string_view name)
{
  const auto member = value.member(name);
  REQUIRE(member.has_value());
  const auto text = member->string();
  REQUIRE(text.has_value());
  return std::string{*text};
}

std::int64_t integerMember(const nacar::json::Value& value,
                           std::string_view name)
{
  const auto member = value.member(name);
  REQUIRE(member.has_value());
  const auto number = member->integer();
  REQUIRE(number.has_value());
  return *number;
}

bool nullMember(const nacar::json::Value& value, std::string_view name)
{
  const auto member = value.member(name);
  REQUIRE(member.has_value());
  return member->kind() == nacar::json::Kind::null;
}

std::vector<nacar::json::Value>
diagnosticsOf(const nacar::json::Document& document)
{
  const auto diagnostics = document.root().member("diagnostics");
  REQUIRE(diagnostics.has_value());
  const auto elements = diagnostics->elements();
  REQUIRE(elements.has_value());
  return *elements;
}
}

TEST_CASE("a valid project with a valid source prints nothing and exits 0")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  writeFile(scratch.path() / "src" / "app" / "App.nac", VALID_SOURCE);
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 0);
  CHECK(result.out.empty());
  CHECK(result.err.empty());
}

TEST_CASE("a valid project in json prints an empty diagnostics array and "
          "exits 0")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  writeFile(scratch.path() / "src" / "App.nac", VALID_SOURCE);
  const auto result = invoke({"check", manifestPath(scratch), "--format=json"});
  CHECK(result.code == 0);
  CHECK(result.out == "{\"version\":1,\"diagnostics\":[]}\n");
  CHECK(result.err.empty());
}

TEST_CASE("a directory argument checks the sources next to its nacar.toml")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  writeFile(scratch.path() / "src" / "a.nac", CHECK_ERROR_SOURCE);
  const auto result = invoke({"check", scratch.path().string()});
  CHECK(result.code == 1);
  CHECK(result.out == "src/a.nac:2:30: Number has no unit; only a bare 0 may "
                      "omit it [check.missing-unit]\n");
}

TEST_CASE("parse and check diagnostics of two files are listed in file order")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  writeFile(scratch.path() / "src" / "b.nac", PARSE_ERROR_SOURCE);
  writeFile(scratch.path() / "src" / "a.nac", CHECK_ERROR_SOURCE);
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 1);
  CHECK(result.err.empty());
  CHECK(result.out ==
        "src/a.nac:2:30: Number has no unit; only a bare 0 may omit it "
        "[check.missing-unit]\n"
        "src/b.nac:1:18: Unexpected character outside a string or comment "
        "[syntax.unexpected-character]\n");
}

TEST_CASE("the json form of two files parses back with positions and codes")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  writeFile(scratch.path() / "src" / "b.nac", PARSE_ERROR_SOURCE);
  writeFile(scratch.path() / "src" / "a.nac", CHECK_ERROR_SOURCE);
  const auto result = invoke({"check", manifestPath(scratch), "--format=json"});
  CHECK(result.code == 1);
  CHECK(result.err.empty());
  const auto document = parseJson(result.out);
  CHECK(integerMember(document.root(), "version") == 1);
  const auto entries = diagnosticsOf(document);
  REQUIRE(entries.size() == 2);
  CHECK(stringMember(entries[0], "file") == "src/a.nac");
  CHECK(integerMember(entries[0], "line") == 2);
  CHECK(integerMember(entries[0], "column") == 30);
  CHECK(integerMember(entries[0], "endLine") == 2);
  CHECK(integerMember(entries[0], "endColumn") == 31);
  CHECK(stringMember(entries[0], "code") == "check.missing-unit");
  CHECK(stringMember(entries[0], "detail").empty());
  CHECK_FALSE(entries[0].contains("path"));
  CHECK(stringMember(entries[1], "file") == "src/b.nac");
  CHECK(integerMember(entries[1], "line") == 1);
  CHECK(integerMember(entries[1], "column") == 18);
  CHECK(integerMember(entries[1], "endColumn") == 19);
  CHECK(stringMember(entries[1], "code") == "syntax.unexpected-character");
}

TEST_CASE("columns count code points, so a multi-byte character before an "
          "error is one column")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  writeFile(scratch.path() / "src" / "app.nac",
            "export component A {\n"
            "    property s: string = \"\xC3\xA9\xC3\xA9\xC3\xA9\" "
            "\xC3\xB1\n}\n");
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 1);
  CHECK(result.out.find("src/app.nac:2:32: ") == 0);
}

TEST_CASE("a source of exactly the size limit is accepted and one byte more "
          "exits 2 with cli.source-too-large")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  const auto path = scratch.path() / "src" / "app.nac";
  writeFile(path,
            sourceOfSize(static_cast<std::size_t>(MAX_SOURCE_FILE_BYTES)));
  const auto accepted = invoke({"check", manifestPath(scratch)});
  CHECK(accepted.code == 0);
  CHECK(accepted.err.empty());

  writeFile(path,
            sourceOfSize(static_cast<std::size_t>(MAX_SOURCE_FILE_BYTES) + 1));
  const auto rejected = invoke({"check", manifestPath(scratch)});
  CHECK(rejected.code == 2);
  CHECK(rejected.out.empty());
  CHECK(rejected.err.find("cli.source-too-large") != std::string::npos);
}

TEST_CASE("a project of exactly the file-count limit is accepted and one more "
          "file exits 2 with cli.too-many-sources")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  const auto directory = scratch.path() / "src";
  for (auto index = std::size_t{0}; index < MAX_SOURCE_FILES; ++index) {
    writeFile(directory / ("f" + std::to_string(index) + ".nac"), "");
  }
  const auto accepted = invoke({"check", manifestPath(scratch)});
  CHECK(accepted.code == 0);

  writeFile(directory / "one-more.nac", "");
  const auto rejected = invoke({"check", manifestPath(scratch)});
  CHECK(rejected.code == 2);
  CHECK(rejected.out.empty());
  CHECK(rejected.err.find("cli.too-many-sources") != std::string::npos);
}

TEST_CASE("a directory symlink cycle under src is not followed")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  writeFile(scratch.path() / "src" / "real" / "bad.nac", PARSE_ERROR_SOURCE);
#if defined(NACAR_TEST_WINDOWS)
  const auto loop =
      nacar::test_support::Junction{scratch.path() / "src" / "loop",
                                    scratch.path() / "src"};
  REQUIRE(loop.error().empty());
  const auto back =
      nacar::test_support::Junction{scratch.path() / "src" / "real" / "back",
                                    scratch.path() / "src"};
  REQUIRE(back.error().empty());
#else
  std::filesystem::create_directory_symlink(scratch.path() / "src",
                                            scratch.path() / "src" / "loop");
  std::filesystem::create_directory_symlink("..", scratch.path() / "src" /
                                                      "real" / "back");
#endif
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 1);
  CHECK(result.out ==
        "src/real/bad.nac:1:18: Unexpected character outside a string or "
        "comment [syntax.unexpected-character]\n");
}

TEST_CASE("only name surrogate reparse points are not descended by the walker")
{
  constexpr auto REPARSE_ATTRIBUTE = std::uint32_t{0x400};
  constexpr auto MOUNT_POINT_TAG = std::uint32_t{0xA0000003};
  constexpr auto SYMLINK_TAG = std::uint32_t{0xA000000C};
  constexpr auto CLOUD_6_TAG = std::uint32_t{0x9000601A};
  constexpr auto DEDUP_TAG = std::uint32_t{0x80000013};
  constexpr auto APPEXECLINK_TAG = std::uint32_t{0x8000001B};
  CHECK(isLinkReparseTag(REPARSE_ATTRIBUTE, MOUNT_POINT_TAG));
  CHECK(isLinkReparseTag(REPARSE_ATTRIBUTE, SYMLINK_TAG));
  CHECK_FALSE(isLinkReparseTag(REPARSE_ATTRIBUTE, CLOUD_6_TAG));
  CHECK_FALSE(isLinkReparseTag(REPARSE_ATTRIBUTE, DEDUP_TAG));
  CHECK_FALSE(isLinkReparseTag(REPARSE_ATTRIBUTE, APPEXECLINK_TAG));
  CHECK_FALSE(isLinkReparseTag(0, MOUNT_POINT_TAG));
}

TEST_CASE("a .nac entry that is a directory exits 2 with cli.not-regular-file")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  std::filesystem::create_directories(scratch.path() / "src" / "dir.nac");
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.not-regular-file") != std::string::npos);
}

TEST_CASE("a src that is a regular file exits 2 with cli.unreadable-directory")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  writeFile(scratch.path() / "src", "not a directory");
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.unreadable-directory") != std::string::npos);
}

TEST_CASE("a manifest problem and a source problem are both printed, the "
          "manifest first")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml",
            "[app]\nname = \"app\"\nid = \"dev\"\nversion = \"1.2.3\"\n");
  writeFile(scratch.path() / "src" / "app.nac", PARSE_ERROR_SOURCE);
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 1);
  CHECK(result.out ==
        manifestPath(scratch) + ":3:6: app.id: " +
            std::string{nacar::cli_errors::INVALID_ID.message} + " [" +
            std::string{nacar::cli_errors::INVALID_ID.code} +
            "]\n"
            "src/app.nac:1:18: Unexpected character outside a string or "
            "comment [syntax.unexpected-character]\n");
}

TEST_CASE("manifest problems in json carry the TOML path and null positions "
          "where none is known")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml",
            "[app]\nname = \"app\"\nid = \"dev.example.app\"\n");
  const auto result = invoke({"check", manifestPath(scratch), "--format=json"});
  CHECK(result.code == 1);
  const auto document = parseJson(result.out);
  const auto entries = diagnosticsOf(document);
  REQUIRE(entries.size() == 1);
  CHECK(stringMember(entries[0], "file") == manifestPath(scratch));
  CHECK(stringMember(entries[0], "path") == "app.version");
  CHECK(nullMember(entries[0], "line"));
  CHECK(nullMember(entries[0], "column"));
  CHECK(nullMember(entries[0], "endLine"));
  CHECK(nullMember(entries[0], "endColumn"));
  CHECK(stringMember(entries[0], "code") == "cli.missing-key");
}

TEST_CASE("a syntax error in the manifest has a line and column in json")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml", "[app]\nname = \"x\"\nid = \n");
  const auto result = invoke({"check", manifestPath(scratch), "--format=json"});
  CHECK(result.code == 1);
  const auto document = parseJson(result.out);
  const auto entries = diagnosticsOf(document);
  REQUIRE(entries.size() == 1);
  CHECK(integerMember(entries[0], "line") == 3);
  CHECK(integerMember(entries[0], "column") == 6);
  CHECK(nullMember(entries[0], "endLine"));
  CHECK_FALSE(entries[0].contains("path"));
}

TEST_CASE("an unknown format or a second format is a usage error")
{
  const auto scratch = ScratchDirectory{};
  writeProject(scratch);
  for (const auto* option : {"--format=xml", "--format=", "--unknown"}) {
    const auto result = invoke({"check", manifestPath(scratch), option});
    CHECK(result.code == 2);
    CHECK(result.out.empty());
    CHECK(result.err.find("cli.usage") != std::string::npos);
  }
  const auto repeated = invoke(
      {"check", manifestPath(scratch), "--format=json", "--format=text"});
  CHECK(repeated.code == 2);
  CHECK(repeated.err.find("cli.usage") != std::string::npos);
}

TEST_CASE("the help lists the check format option and the compile command")
{
  const auto result = invoke({"help"});
  CHECK(result.out.find("check [path] [--format=text|json]") !=
        std::string::npos);
  CHECK(result.out.find("compile <source.nac> --out <file>") !=
        std::string::npos);
}
