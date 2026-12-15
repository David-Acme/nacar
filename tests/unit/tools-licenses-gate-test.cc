#include "scratch-directory.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <gates/gate-errors.hxx>
#include <gates/licenses-gate.hxx>
#include <gates/tree-gate.hxx>
#include <gates/violation.hxx>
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
constexpr auto GOOD_CONANFILE =
    std::string_view{"[requires]\nfmt/12.2.1\n\n[test_requires]\ncatch2/3.16.1"
                     "\n\n[generators]\nCMakeDeps\n"};
constexpr auto GOOD_GRAPH =
    std::string_view{"linux Debug catch2/3.16.1 fmt/12.2.1\n"
                     "linux Release catch2/3.16.1 fmt/12.2.1\n"};
constexpr auto GOOD_RECORDS = std::string_view{
    "fmt | 12.2.1 | MIT | link | conan | https://example.org/fmt/LICENSE\n"
    "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
    "https://example.org/catch2/LICENSE.txt\n"
    "GraphemeBreakTest | 18.0.0 | Unicode-3.0 | data | tests/data/unicode | "
    "https://www.unicode.org/license.txt\n"};

class LicenseTree
{
public:
  LicenseTree()
  {
    write("licenses/allowlist.txt", GOOD_ALLOWLIST);
    write("conanfile.txt", GOOD_CONANFILE);
    write("conan/profiles/linux", "[settings]\nos=Linux\n");
    write("licenses/conan-graph.txt", GOOD_GRAPH);
    write("licenses/third-party.txt", GOOD_RECORDS);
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

bool reports(const std::vector<nacar::gates::Violation>& violations,
             std::string_view path, std::string_view text)
{
  return std::ranges::any_of(violations, [&](const auto& violation) {
    return violation.path == path &&
           violation.message.find(text) != std::string::npos;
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
  CHECK(reports(violations, "licenses/third-party.txt",
                "catch2: license GPL-2.0-only is not in the allowlist"));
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

  CHECK(reports(violationsOf(tree), "licenses/third-party.txt",
                "fmt: license Apache-2.0 OR MIT is not in the allowlist"));
}

TEST_CASE("a Conan requirement without a record is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(violationsOf(tree), "licenses/conan-graph.txt",
                "fmt/12.2.1 has no record in licenses/third-party.txt"));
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

  CHECK(reports(violationsOf(tree), "licenses/conan-graph.txt",
                "no record of fmt/12.2.1 (the records name another version)"));
}

TEST_CASE("a conanfile requirement missing from the graph is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conanfile.txt",
             "[requires]\nfmt/12.2.1\nyyjson/0.12.0\n\n[test_requires]\n"
             "catch2/3.16.1\n");

  CHECK(reports(violationsOf(tree), "conanfile.txt",
                "requires yyjson/0.12.0, which conan-graph.txt does not list"));
}

TEST_CASE("a profile without a Release graph is reported")
{
  const auto tree = LicenseTree{};
  tree.write("conan/profiles/mac", "[settings]\nos=Macos\n");

  CHECK(reports(violationsOf(tree), "licenses/conan-graph.txt",
                "no Release graph for profile mac"));
}

TEST_CASE("a record for a package that the graph does not lock is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             std::string{GOOD_RECORDS} + "zlib | 1.3 | Zlib | link | conan | "
                                         "https://example.org/zlib/LICENSE\n");

  CHECK(reports(violationsOf(tree), "licenses/third-party.txt",
                "zlib is not in licenses/conan-graph.txt"));
}

TEST_CASE("a record with five fields is reported as malformed")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | MIT | link | https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(violationsOf(tree), "licenses/third-party.txt",
                "record needs six non-empty fields"));
}

TEST_CASE("a record with an unknown use is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | MIT | tool | conan | "
             "https://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(violationsOf(tree), "licenses/third-party.txt",
                "fmt: use must be link, build, test or data"));
}

TEST_CASE("a record whose source is not an https URL is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             "fmt | 12.2.1 | MIT | link | conan | "
             "http://example.org/fmt/LICENSE\n"
             "catch2 | 3.16.1 | BSL-1.0 | test | conan | "
             "https://example.org/catch2/LICENSE.txt\n");

  CHECK(reports(violationsOf(tree), "licenses/third-party.txt",
                "fmt: source must be an https URL"));
}

TEST_CASE("a record whose location does not exist is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/third-party.txt",
             std::string{GOOD_RECORDS} +
                 "Missing | 1.0 | MIT | data | src/missing.bin | "
                 "https://example.org/missing/LICENSE\n");

  CHECK(reports(violationsOf(tree), "licenses/third-party.txt",
                "Missing: location does not exist: src/missing.bin"));
}

TEST_CASE("a data file under tests/data without a record is reported")
{
  const auto tree = LicenseTree{};
  tree.write("tests/data/other/sample.json", "{}\n");

  CHECK(reports(violationsOf(tree), "tests/data/other/sample.json",
                "data file has no record in licenses/third-party.txt"));
}

TEST_CASE("a graph line with an unknown build type is reported")
{
  const auto tree = LicenseTree{};
  tree.write("licenses/conan-graph.txt",
             "linux Dbg catch2/3.16.1 fmt/12.2.1\n"
             "linux Release catch2/3.16.1 fmt/12.2.1\n");

  CHECK(reports(violationsOf(tree), "licenses/conan-graph.txt",
                "graph line needs a profile, Debug or Release"));
}

TEST_CASE("a locked Cargo package without a record is reported")
{
  const auto tree = LicenseTree{};
  tree.write(
      "tests/abi/rust/Cargo.lock",
      "version = 4\n\n[[package]]\nname = \"app\"\nversion = \"0.1.0\"\n\n"
      "[[package]]\nname = \"nom\"\nversion = \"7.1.3\"\nsource = "
      "\"registry+https://github.com/rust-lang/crates.io-index\"\n");

  CHECK(reports(violationsOf(tree), "tests/abi/rust/Cargo.lock",
                "nom/7.1.3 has no record in licenses/third-party.txt"));
}

TEST_CASE("a missing allowlist is an unreadable file error")
{
  const auto tree = LicenseTree{};
  fs::remove(tree.root() / "licenses" / "allowlist.txt");

  const auto result = nacar::gates::checkLicenses(tree.root());

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNREADABLE_FILE));
}

TEST_CASE("the tree gate runs the licenses check for the licenses name")
{
  const auto tree = LicenseTree{};

  const auto result = nacar::gates::checkTree("licenses", tree.root());

  REQUIRE(result.has_value());
  CHECK(result->empty());
}
