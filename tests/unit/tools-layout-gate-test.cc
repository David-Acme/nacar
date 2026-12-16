#include "gates/layout-gate.hxx"
#include "gates/violation.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string_view>
#include <vector>

namespace
{
using nacar::gates::checkLayout;
using nacar::gates::Violation;

std::vector<Violation> check(std::string_view path,
                             std::string_view text = "#pragma once\n")
{
  return checkLayout(path, text);
}

std::size_t countOf(std::string_view path,
                    std::string_view text = "#pragma once\n")
{
  return check(path, text).size();
}

constexpr auto DIRECTORY_MESSAGE =
    "directory name not allowed (scripts, utils, util, common, helpers, misc)";
constexpr auto ROOT_MESSAGE = "C or C++ file outside include, src, tests, "
                              "tools, plugins, hosts or examples";
constexpr auto KEBAB_MESSAGE = "file name must be kebab-case";
constexpr auto UNIT_MESSAGE = "unit test file name must end in -test.cc";
constexpr auto PRAGMA_MESSAGE = "header must start with #pragma once";
constexpr auto MARKDOWN_MESSAGE = "markdown is only allowed under docs/ or as "
                                  "README.md, RULES.md or CONTEXT.md";
}

TEST_CASE("a file in a banned directory name is reported without a line")
{
  const auto violations = check("src/utils/a.cc", "int a;\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() == Violation{.path = "src/utils/a.cc",
                                        .line = 0,
                                        .message = DIRECTORY_MESSAGE});
}

TEST_CASE("every banned directory name is reported")
{
  for (const auto name :
       {"scripts", "utils", "util", "common", "helpers", "misc"}) {
    const auto path = std::string{"tools/"} + name + "/a.cc";
    CHECK(countOf(path, "int a;\n") >= 1);
  }
  CHECK(countOf("src/miscellany/a.cc", "int a;\n") == 0);
}

TEST_CASE("a C or C++ file outside the allowed roots is reported")
{
  const auto violations = check("docs/a.cc", "int a;\n");

  REQUIRE(!violations.empty());
  CHECK(violations.front().message == ROOT_MESSAGE);
}

TEST_CASE("each allowed root accepts C++ files")
{
  for (const auto root : {"include/", "src/", "tests/", "tools/", "plugins/",
                          "hosts/", "examples/"}) {
    CHECK(countOf(std::string{root} + "a.cc", "int a;\n") == 0);
  }
}

TEST_CASE("a kebab-case file name is accepted")
{
  CHECK(countOf("src/base/a1-b2.cc", "int a;\n") == 0);
  CHECK(countOf("src/base/a.hxx.in", "int a;\n") == 0);
}

TEST_CASE("a file name that is not kebab-case is reported")
{
  for (const auto path : {"src/Bad.cc", "src/a_b.cc", "src/a--b.cc",
                          "src/-a.cc", "src/a-.cc", "src/a b.cc"}) {
    const auto violations = check(path, "int a;\n");
    REQUIRE(!violations.empty());
    CHECK(violations.front().message == KEBAB_MESSAGE);
  }
}

TEST_CASE("a file with no stem is not kebab-case")
{
  CHECK(countOf("src/.cc", "int a;\n") >= 1);
  CHECK(countOf("src/Empty", "int a;\n") == 0);
}

TEST_CASE("a unit test must end in -test.cc")
{
  CHECK(countOf("tests/unit/base-error-test.cc", "int a;\n") == 0);
  const auto violations = check("tests/unit/base-error.cc", "int a;\n");
  REQUIRE(!violations.empty());
  CHECK(violations.front().message == UNIT_MESSAGE);
}

TEST_CASE("a header must start with pragma once")
{
  CHECK(countOf("src/a.hxx", "#pragma once\nint a;\n") == 0);
  const auto violations = check("src/a.hxx", "int a;\n#pragma once\n");
  REQUIRE(violations.size() == 1);
  CHECK(violations.front().message == PRAGMA_MESSAGE);
}

TEST_CASE("a C header is checked for pragma once too")
{
  CHECK(countOf("include/nacar/a.h", "int a;\n") == 1);
  CHECK(countOf("include/nacar/a.h", "#pragma once\n") == 0);
}

TEST_CASE("the ABI header may use an include guard instead of pragma once")
{
  CHECK(countOf("include/nacar/nacar.h", "#ifndef NACAR_NACAR_H\n") == 0);
}

TEST_CASE("a pragma once after a blank line still counts as the first line")
{
  CHECK(countOf("src/a.hxx", "\n\n#pragma once\n") == 0);
}

TEST_CASE("a header with only pragma once and no newline is accepted")
{
  CHECK(countOf("src/a.hxx", "#pragma once") == 0);
}

TEST_CASE("a pragma line with a different pragma is reported")
{
  CHECK(countOf("src/a.hxx", "#pragma message(\"x\")\n") == 1);
}

TEST_CASE("a header that cannot be scanned is left to the other gates")
{
  CHECK(countOf("src/a.hxx", "/* open\n") == 0);
}

TEST_CASE("a .hxx.in template does not need pragma once")
{
  CHECK(countOf("src/base/log/log-config.hxx.in", "int a;\n") == 0);
}

TEST_CASE("a markdown file is allowed under docs and as a root document")
{
  CHECK(countOf("docs/decisions/0001-clang-tidy-baseline.md", "# a\n") == 0);
  CHECK(countOf("README.md", "# a\n") == 0);
  CHECK(countOf("RULES.md", "# a\n") == 0);
  CHECK(countOf("CONTEXT.md", "# a\n") == 0);
}

TEST_CASE("a markdown file elsewhere is reported")
{
  const auto violations = check("notes.md", "# a\n");
  REQUIRE(violations.size() == 1);
  CHECK(violations.front().message == MARKDOWN_MESSAGE);
  CHECK(countOf("src/notes.md", "# a\n") == 1);
}

TEST_CASE("a CMake file is not checked by the layout gate")
{
  CHECK(countOf("CMakeLists.txt", "set(A 1)\n") == 0);
  CHECK(countOf("cmake/nacar-x.cmake", "set(A 1)\n") == 0);
}

TEST_CASE("a kebab-case name rejects bytes after z")
{
  CHECK(countOf("src/a{b.cc", "int a;\n") >= 1);
  CHECK(countOf("src/a\xC3\xA9.cc", "int a;\n") >= 1);
}

TEST_CASE("a header of only blank lines has no pragma once")
{
  const auto violations = check("src/a.hxx", "\n\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().message == PRAGMA_MESSAGE);
}

TEST_CASE("a header that starts with another directive has no pragma once")
{
  CHECK(countOf("src/a.hxx", "#define A 1\n") == 1);
}

TEST_CASE("a header with an unknown pragma word has no pragma once")
{
  CHECK(countOf("src/a.hxx", "#pragma twice\n") == 1);
}

TEST_CASE("a header that is only a pragma keyword has no pragma once")
{
  CHECK(countOf("src/a.hxx", "#pragma") == 1);
}
