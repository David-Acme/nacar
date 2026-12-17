#include "gates/gate-errors.hxx"
#include "gates/licenses-gate.hxx"
#include "gates/tree-gate.hxx"
#include "gates/violation.hxx"
#include "scratch-directory.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <nacar/base/error/error-definition.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace
{
namespace fs = std::filesystem;
using nacar::test_support::ScratchDirectory;
using nacar::test_support::writeFile;

constexpr auto GOOD_ALLOWLIST = std::string_view{"MIT\nBSL-1.0\nUnicode-3.0\n"};
constexpr auto GOOD_TEST_ALLOWLIST = std::string_view{"Bitstream-Vera\n"};
constexpr auto GOOD_CONANFILE =
    std::string_view{R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1")
        self.test_requires("catch2/3.16.1")
)PY"};
constexpr auto TOOL_CONANFILE =
    std::string_view{R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1")
        self.test_requires("catch2/3.16.1")

    def build_requirements(self):
        self.tool_requires("slang/2026.24.1")
)PY"};
constexpr auto GOOD_GRAPH =
    std::string_view{"linux Debug catch2/3.16.1 fmt/12.2.1\n"
                     "linux Release catch2/3.16.1 fmt/12.2.1\n"};
constexpr auto GOOD_RECORDS = std::string_view{
    "fmt | 12.2.1 | MIT | link | conan | https://example.org/fmt/LICENSE\n"
    "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
    "https://example.org/catch2/LICENSE.txt\n"
    "GraphemeBreakTest | 18.0.0 | Unicode-3.0 | data | tests/data/unicode | "
    "https://www.unicode.org/license.txt\n"};
constexpr auto GOOD_NOTICES =
    std::string_view{"# Third-party notices\n\n## fmt\n"};

class LicenseTree
{
public:
  LicenseTree()
  {
    write("licenses/allowlist.txt", GOOD_ALLOWLIST);
    write("licenses/allowlist-test.txt", GOOD_TEST_ALLOWLIST);
    write("conanfile.py", GOOD_CONANFILE);
    write("conan/profiles/linux", "[settings]\nos=Linux\n");
    write("licenses/conan-graph.txt", GOOD_GRAPH);
    write("licenses/third-party.txt", GOOD_RECORDS);
    write("docs/THIRD-PARTY-NOTICES.md", GOOD_NOTICES);
    write("tests/data/unicode/GraphemeBreakTest.txt", "# data\n");
  }

  const fs::path& root() const { return scratch_.path(); }

  void write(std::string_view relative, std::string_view contents) const
  {
    writeFile(root() / relative, contents);
  }

private:
  ScratchDirectory scratch_;
};

struct ReportsSpec
{
  const std::vector<nacar::gates::Violation>& violations;
  std::string_view path;
  std::string_view text;
};

bool reports(ReportsSpec spec)
{
  return std::ranges::any_of(spec.violations, [&](const auto& violation) {
    return violation.path == spec.path &&
           violation.message.find(spec.text) != std::string::npos;
  });
}

std::vector<nacar::gates::Violation> violationsOf(const LicenseTree& tree)
{
  const auto result = nacar::gates::checkLicenses(tree.root());
  REQUIRE(result.has_value());
  return *result;
}
}

TEST_CASE("a complete tree with allowlisted licenses has no violations")
{
  const auto tree = LicenseTree{};

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a record with a GPL license is reported on its line")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | GPL-2.0-only | link | conan | "
             "https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n"
             "GraphemeBreakTest | 18.0.0 | Unicode-3.0 | data | "
             "tests/data/unicode | https://www.unicode.org/license.txt\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{
            .path = "licenses/third-party.txt",
            .line = 1,
            .message = "fmt: license GPL-2.0-only is not in the allowlist"});
}

TEST_CASE("every term of an AND expression must be allowlisted")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | MIT AND Unicode-3.0 | link | conan | "
             "https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | MIT AND GPL-2.0-only | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n"
             "GraphemeBreakTest | 18.0.0 | Unicode-3.0 | data | "
             "tests/data/unicode | https://www.unicode.org/license.txt\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(reports(
      ReportsSpec{.violations = violations,
                  .path = "licenses/third-party.txt",
                  .text =
                      "catch2: license GPL-2.0-only is not in the allowlist"}));
}

TEST_CASE("an OR expression is not an allowlisted license")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | Apache-2.0 OR MIT | link | conan | "
             "https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n"
             "GraphemeBreakTest | 18.0.0 | Unicode-3.0 | data | "
             "tests/data/unicode | https://www.unicode.org/license.txt\n");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "licenses/third-party.txt",
      .text = "fmt: license Apache-2.0 OR MIT is not in the allowlist"}));
}

TEST_CASE("a Conan requirement without a record is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(
      ReportsSpec{.violations = violationsOf(tree),
                  .path = "licenses/conan-graph.txt",
                  .text =
                      "fmt/12.2.1 has no record in licenses/third-party.txt"}));
}

TEST_CASE(
    "a record whose version differs from the locked Conan version is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.1.0 | MIT | link | conan | "
             "https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "licenses/conan-graph.txt",
      .text = "no record of fmt/12.2.1 (the records name another version)"}));
}

TEST_CASE("a conanfile.py requirement missing from the graph is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1")
        self.requires("yyjson/0.12.0")
        self.test_requires("catch2/3.16.1")
)PY");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "conanfile.py",
      .text = "requires yyjson/0.12.0, which conan-graph.txt does not list"}));
}

TEST_CASE("a requirement with a version other than the graph is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt/12.1.0\n"
             "linux Release catch2/3.16.1 fmt/12.1.0\n");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "conanfile.py",
      .text = "requires fmt/12.2.1, which conan-graph.txt does not list"}));
}

TEST_CASE("a test requirement missing from the graph is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1")
        self.test_requires("yyjson/0.12.0")
)PY");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "conanfile.py",
      .text = "requires yyjson/0.12.0, which conan-graph.txt does not list"}));
}

TEST_CASE("a self.requires argument that is not a plain literal is reported on "
          "its line")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        name = "fmt/12.2.1"
        self.requires(name)
        self.test_requires("catch2/3.16.1")
)PY");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{
            .path = "conanfile.py",
            .line = 7,
            .message =
                "self.requires argument must be one plain string literal"});
}

TEST_CASE(
    "a self.requires call with extra arguments or split literals is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1", options={})
        self.requires("fmt/" "12.2.1")
        self.test_requires("catch2/3.16.1")
)PY");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 2);
  CHECK(violations[0].line == 6);
  CHECK(violations[1].line == 7);
  CHECK(reports(ReportsSpec{
      .violations = violations,
      .path = "conanfile.py",
      .text = "self.requires argument must be one plain string literal"}));
}

TEST_CASE(
    "a requirement in a conditional branch is accepted when one profile has it")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1")
        self.test_requires("catch2/3.16.1")
        if self.settings.os == "Windows":
            self.requires("sdl/3.4.16")
)PY");
  tree.write("conan/profiles/windows", "[settings]\nos=Windows\n");
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt/12.2.1\n"
             "linux Release catch2/3.16.1 fmt/12.2.1\n"
             "windows Debug catch2/3.16.1 fmt/12.2.1 sdl/3.4.16\n"
             "windows Release catch2/3.16.1 fmt/12.2.1 sdl/3.4.16\n");
  tree.write("licenses/third-party.txt",
             std::string{GOOD_RECORDS} +
                 "sdl | 3.4.16 | Zlib | link | conan | "
                 "https://example.org/sdl/LICENSE.txt\n");
  tree.write("licenses/allowlist.txt", "MIT\nBSL-1.0\nUnicode-3.0\nZlib\n");
  tree.write("docs/THIRD-PARTY-NOTICES.md", "## fmt\n\n## sdl\n");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a conditional requirement that no profile graph lists is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1")
        self.test_requires("catch2/3.16.1")
        if self.settings.os == "Windows":
            self.requires("sdl/3.4.16")
)PY");
  tree.write("conan/profiles/windows", "[settings]\nos=Windows\n");
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt/12.2.1\n"
             "linux Release catch2/3.16.1 fmt/12.2.1\n"
             "windows Debug catch2/3.16.1 fmt/12.2.1\n"
             "windows Release catch2/3.16.1 fmt/12.2.1\n");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "conanfile.py",
      .text = "requires sdl/3.4.16, which conan-graph.txt does not list"}));
}

TEST_CASE("commented and quoted self.requires text is not a requirement")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        # self.requires("gplthing/1.0")
        note = 'self.requires("gplthing/1.0")'
        self.requires("fmt/12.2.1")
        self.test_requires("catch2/3.16.1")
)PY");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a self.requires call whose literal is on the next line is read")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        self.requires(
            "fmt/12.2.1")
        self.test_requires("catch2/3.16.1")
)PY");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a self.requires call that is not closed is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    def requirements(self):
        self.requires("fmt/12.2.1"
)PY");

  CHECK(reports(ReportsSpec{.violations = violationsOf(tree),
                            .path = "conanfile.py",
                            .text = "self.requires call is not closed"}));
}

TEST_CASE("an unterminated string at the top level of conanfile.py is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile

note = "unterminated
)PY");

  CHECK(reports(
      ReportsSpec{.violations = violationsOf(tree),
                  .path = "conanfile.py",
                  .text = "unterminated string literal in conanfile.py"}));
}

TEST_CASE("a conanfile.txt is read only when it exists")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.txt",
             "[requires]\nfmt/12.2.1\nyyjson/0.12.0\n\n[test_requires]\n"
             "catch2/3.16.1\n");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "conanfile.txt",
      .text = "requires yyjson/0.12.0, which conan-graph.txt does not list"}));
}

TEST_CASE("a tool package in the graph needs no record")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt/12.2.1 tool:cmake/4.5.0\n"
             "linux Release catch2/3.16.1 fmt/12.2.1 tool:cmake/4.5.0\n");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a record for a tool package is reported as not in the graph")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt/12.2.1 tool:cmake/4.5.0\n"
             "linux Release catch2/3.16.1 fmt/12.2.1 tool:cmake/4.5.0\n");
  tree.write("licenses/third-party.txt",
             std::string{GOOD_RECORDS} +
                 "cmake | 4.5.0 | BSD-3-Clause | build | conan | "
                 "https://example.org/cmake/LICENSE\n");

  CHECK(
      reports(ReportsSpec{.violations = violationsOf(tree),
                          .path = "licenses/third-party.txt",
                          .text = "cmake is not in licenses/conan-graph.txt"}));
}

TEST_CASE("a tool package with a malformed name is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt/12.2.1 tool:cmake\n"
             "linux Release catch2/3.16.1 fmt/12.2.1\n");

  CHECK(reports(ReportsSpec{.violations = violationsOf(tree),
                            .path = "licenses/conan-graph.txt",
                            .text = "tool:cmake is not name/version"}));
}

TEST_CASE("a tool_requires listed as a tool in the graph needs no record")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", TOOL_CONANFILE);
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt/12.2.1 tool:slang/2026.24.1\n"
             "linux Release catch2/3.16.1 fmt/12.2.1 tool:slang/2026.24.1\n");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a tool_requires missing from the graph as a tool is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", TOOL_CONANFILE);

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "conanfile.py",
      .text = "tool_requires slang/2026.24.1, which conan-graph.txt does not "
              "list as tool:slang/2026.24.1"}));
}

TEST_CASE("a host line in the graph does not satisfy a tool_requires")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", TOOL_CONANFILE);
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt/12.2.1 slang/2026.24.1\n"
             "linux Release catch2/3.16.1 fmt/12.2.1 slang/2026.24.1\n");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "conanfile.py",
      .text = "tool_requires slang/2026.24.1, which conan-graph.txt does not "
              "list as tool:slang/2026.24.1"}));
}

TEST_CASE("a tool_requires argument that is not a plain literal names the call")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", "class NacarConan(ConanFile):\n"
                             "    def build_requirements(self):\n"
                             "        self.tool_requires(SLANG)\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(
      violations.front() ==
      nacar::gates::Violation{
          .path = "conanfile.py",
          .line = 3,
          .message =
              "self.tool_requires argument must be one plain string literal"});
}

TEST_CASE("a profile without a Release graph is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conan/profiles/mac", "[settings]\nos=Macos\n");

  CHECK(reports(ReportsSpec{.violations = violationsOf(tree),
                            .path = "licenses/conan-graph.txt",
                            .text = "no Release graph for profile mac"}));
}

TEST_CASE("a record for a package that the graph does not lock is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             std::string{GOOD_RECORDS} + "zlib | 1.3 | Zlib | link | conan | "
                                         "https://example.org/zlib/LICENSE\n");

  CHECK(
      reports(ReportsSpec{.violations = violationsOf(tree),
                          .path = "licenses/third-party.txt",
                          .text = "zlib is not in licenses/conan-graph.txt"}));
}

TEST_CASE("a record with five fields is reported as malformed")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | MIT | link | https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(ReportsSpec{.violations = violationsOf(tree),
                            .path = "licenses/third-party.txt",
                            .text = "record needs six non-empty fields"}));
}

TEST_CASE("a record with an unknown use is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | MIT | tool | conan | "
             "https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(
      ReportsSpec{.violations = violationsOf(tree),
                  .path = "licenses/third-party.txt",
                  .text = "fmt: use must be link, build, test or data"}));
}

TEST_CASE("a record whose source is not an https URL is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | MIT | link | conan | "
             "http://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(ReportsSpec{.violations = violationsOf(tree),
                            .path = "licenses/third-party.txt",
                            .text = "fmt: source must be an https URL"}));
}

TEST_CASE("a record whose location does not exist is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             std::string{GOOD_RECORDS} +
                 "Missing | 1.0 | MIT | data | src/missing.bin | "
                 "https://example.org/missing/LICENSE\n");

  CHECK(reports(
      ReportsSpec{.violations = violationsOf(tree),
                  .path = "licenses/third-party.txt",
                  .text =
                      "Missing: location does not exist: src/missing.bin"}));
}

TEST_CASE("a data file under tests/data without a record is reported")
{
  const auto tree = LicenseTree{};
  tree.write("tests/data/other/sample.json", "{}\n");

  CHECK(reports(
      ReportsSpec{.violations = violationsOf(tree),
                  .path = "tests/data/other/sample.json",
                  .text =
                      "data file has no record in licenses/third-party.txt"}));
}

TEST_CASE("a graph line with an unknown build type is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/conan-graph.txt",
             "linux Dbg catch2/3.16.1 fmt/12.2.1\n"
             "linux Release catch2/3.16.1 fmt/12.2.1\n");

  CHECK(reports(
      ReportsSpec{.violations = violationsOf(tree),
                  .path = "licenses/conan-graph.txt",
                  .text = "graph line needs a profile, Debug or Release"}));
}

TEST_CASE("a license accepted only for tests is reported on a link record")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | Bitstream-Vera | link | conan | "
             "https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "licenses/third-party.txt",
      .text = "fmt: license Bitstream-Vera is accepted only in records with "
              "use test or data"}));
}

TEST_CASE(
    "a license accepted only for tests is accepted on a test or data record")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | Bitstream-Vera | test | conan | "
             "https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n"
             "GraphemeBreakTest | 18.0.0 | Bitstream-Vera | data | "
             "tests/data/unicode | https://www.unicode.org/license.txt\n");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a LicenseRef term needs its text under licenses")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/allowlist.txt",
             "MIT\nBSL-1.0\nUnicode-3.0\nLicenseRef-Thing\n");
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | MIT AND LicenseRef-Thing | link | conan | "
             "https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n"
             "GraphemeBreakTest | 18.0.0 | Unicode-3.0 | data | "
             "tests/data/unicode | https://www.unicode.org/license.txt\n");

  CHECK(reports(ReportsSpec{
      .violations = violationsOf(tree),
      .path = "licenses/third-party.txt",
      .text = "fmt: license text licenses/LicenseRef-Thing.txt is missing"}));

  tree.write("licenses/LicenseRef-Thing.txt", "Thing license text\n");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a data file under tests/data needs its record even in a sub folder")
{
  const auto tree = LicenseTree{};
  tree.write("tests/data/other/deep/sample.json", "{}\n");

  CHECK(reports(
      ReportsSpec{.violations = violationsOf(tree),
                  .path = "tests/data/other/deep/sample.json",
                  .text =
                      "data file has no record in licenses/third-party.txt"}));
}

TEST_CASE("a locked Cargo package without a record is reported")
{
  const auto tree = LicenseTree{};
  tree.write(
      "bindings/rust/Cargo.lock",
      "version = 4\n\n[[package]]\nname = \"app\"\nversion = \"0.1.0\"\n\n"
      "[[package]]\nname = \"nom\"\nversion = \"7.1.3\"\nsource = "
      "\"registry+https://github.com/rust-lang/crates.io-index\"\n");

  CHECK(reports(
      ReportsSpec{.violations = violationsOf(tree),
                  .path = "bindings/rust/Cargo.lock",
                  .text =
                      "nom/7.1.3 has no record in licenses/third-party.txt"}));
}

TEST_CASE("a missing allowlist is an unreadable file error")
{
  const auto tree = LicenseTree{};
  fs::remove(tree.root() / "licenses" / "allowlist.txt");

  const auto result = nacar::gates::checkLicenses(tree.root());

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNREADABLE_FILE));
}

TEST_CASE("a missing test allowlist is an unreadable file error")
{
  const auto tree = LicenseTree{};
  fs::remove(tree.root() / "licenses" / "allowlist-test.txt");

  const auto result = nacar::gates::checkLicenses(tree.root());

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNREADABLE_FILE));
}

TEST_CASE("a link record needs a notice heading with exactly its name")
{
  const auto tree = LicenseTree{};
  tree.write("docs/THIRD-PARTY-NOTICES.md",
             "## Fmt\n### fmt\n## fmt library\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(
      violations.front() ==
      nacar::gates::Violation{
          .path = "licenses/third-party.txt",
          .line = 1,
          .message = "fmt: docs/THIRD-PARTY-NOTICES.md has no heading ## fmt"});
}

TEST_CASE("each link record is checked against its own notice heading")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt/12.2.1 yoga/3.2.0\n"
             "linux Release catch2/3.16.1 fmt/12.2.1 yoga/3.2.0\n");
  tree.write("licenses/third-party.txt",
             std::string{GOOD_RECORDS} + "yoga | 3.2.0 | MIT | link | conan | "
                                         "https://example.org/yoga/LICENSE\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{
            .path = "licenses/third-party.txt",
            .line = 4,
            .message =
                "yoga: docs/THIRD-PARTY-NOTICES.md has no heading ## yoga"});
}

TEST_CASE("test and data records need no notice heading")
{
  const auto tree = LicenseTree{};
  tree.write("docs/THIRD-PARTY-NOTICES.md", "## fmt\n");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a notice heading with trailing spaces still names its record")
{
  const auto tree = LicenseTree{};
  tree.write("docs/THIRD-PARTY-NOTICES.md", "## fmt   \n");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a missing notices file is an unreadable file error")
{
  const auto tree = LicenseTree{};
  fs::remove(tree.root() / "docs" / "THIRD-PARTY-NOTICES.md");

  const auto result = nacar::gates::checkLicenses(tree.root());

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNREADABLE_FILE));
}

TEST_CASE("a triple-quoted string or an escape hides no requirement")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", R"PY(from conan import ConanFile


class NacarConan(ConanFile):
    note = """self.requires("gplthing/1.0")
    \"\"\" with a \\ escape"""
    quoted = 'it\'s self.requires("gplthing/2.0")'
    def requirements(self):
        self.requires("fmt/12.2.1")
        self.test_requires("catch2/3.16.1")
)PY");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("an unterminated triple-quoted string is reported in conanfile.py")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", "note = \"\"\"never closed\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{
            .path = "conanfile.py",
            .line = 1,
            .message = "unterminated string literal in conanfile.py"});
}

TEST_CASE(
    "a requires call whose string is unterminated is reported as not closed")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", "class NacarConan(ConanFile):\n"
                             "    def requirements(self):\n"
                             "        self.requires(\"fmt/12.2.1)\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{
            .path = "conanfile.py",
            .line = 3,
            .message = "self.requires call is not closed: missing parenthesis "
                       "or unterminated string"});
}

TEST_CASE("a nested parenthesis in a requires call is not a plain literal")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", "class NacarConan(ConanFile):\n"
                             "    def requirements(self):\n"
                             "        self.requires(pin(\"fmt/12.2.1\"))\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{
            .path = "conanfile.py",
            .line = 3,
            .message =
                "self.requires argument must be one plain string literal"});
}

TEST_CASE("a comment inside a requires call is not a plain literal")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", "class NacarConan(ConanFile):\n"
                             "    def requirements(self):\n"
                             "        self.requires(  # pinned\n"
                             "            \"fmt/12.2.1\")\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{
            .path = "conanfile.py",
            .line = 3,
            .message =
                "self.requires argument must be one plain string literal"});
}

TEST_CASE("a requires call without parentheses is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", "class NacarConan(ConanFile):\n"
                             "    def requirements(self):\n"
                             "        self.requires \"fmt/12.2.1\"\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{
            .path = "conanfile.py",
            .line = 3,
            .message = "self.requires must be called with parentheses"});
}

TEST_CASE("blanks between a requires name and its parenthesis are allowed")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", "class NacarConan(ConanFile):\n"
                             "    def requirements(self):\n"
                             "        self.requires   (\"fmt/12.2.1\")\n"
                             "        self.test_requires(\"catch2/3.16.1\")\n");

  CHECK(violationsOf(tree).empty());
}

TEST_CASE("a requirement without a version in conanfile.py is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.py", "class NacarConan(ConanFile):\n"
                             "    def requirements(self):\n"
                             "        self.requires(\"fmt\")\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{.path = "conanfile.py",
                                .line = 3,
                                .message = "requirement needs name/version"});
}

TEST_CASE("a graph token without a version is reported on its line")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/conan-graph.txt",
             "linux Debug catch2/3.16.1 fmt\n"
             "linux Release catch2/3.16.1 fmt/12.2.1\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{.path = "licenses/conan-graph.txt",
                                .line = 1,
                                .message = "fmt is not name/version"});
}

TEST_CASE("conanfile.txt pins are read only from its requirement sections")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.txt", "[options]\n"
                              "shared=False\n"
                              "\n"
                              "[requires]\n"
                              "fmt\n"
                              "[test_requires]\n"
                              "catch2/3.16.1\n");

  const auto violations = violationsOf(tree);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{.path = "conanfile.txt",
                                .line = 5,
                                .message = "requirement needs name/version"});
}

TEST_CASE("each licences input that is missing is an unreadable file error")
{
  for (const auto* path : {"licenses/third-party.txt",
                           "licenses/conan-graph.txt", "conanfile.py"}) {
    const auto tree = LicenseTree{};
    fs::remove(tree.root() / path);

    const auto result = nacar::gates::checkLicenses(tree.root());

    REQUIRE(!result.has_value());
    CHECK(nacar::is(result.error(), nacar::gate_errors::UNREADABLE_FILE));
  }
}

TEST_CASE("the tree gate runs the licenses check for the licenses name")
{
  const auto tree = LicenseTree{};

  const auto result = nacar::gates::checkTree("licenses", tree.root());

  REQUIRE(result.has_value());
  CHECK(result->empty());
}
