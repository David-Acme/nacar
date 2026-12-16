#include "gates/comments-gate.hxx"
#include "gates/source-scanner.hxx"
#include "gates/violation.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string_view>
#include <vector>

namespace
{
using nacar::gates::checkComments;
using nacar::gates::cmakeComments;
using nacar::gates::Comment;
using nacar::gates::Violation;

std::size_t countOf(std::string_view path, std::string_view text)
{
  return checkComments(path, text).size();
}
}

TEST_CASE("a C++ line comment is reported on its line")
{
  const auto violations = checkComments("src/a.cc", "int a;\n// note\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "src/a.cc");
  CHECK(violations.front().line == 2);
  CHECK(violations.front().message ==
        "comment not allowed; documentation lives in docs/");
}

TEST_CASE("every C++ comment is reported, block comments by their first line")
{
  const auto violations =
      checkComments("include/nacar/a.hxx", "/* a\n b */ int x; // c\n");

  REQUIRE(violations.size() == 2);
  CHECK(violations[0].line == 1);
  CHECK(violations[1].line == 2);
}

TEST_CASE("C and header and template files are checked as C++")
{
  CHECK(countOf("tests/abi/abi-c-test.c", "// c\n") == 1);
  CHECK(countOf("include/nacar/a.h", "// c\n") == 1);
  CHECK(countOf("src/base/log/log-config.hxx.in", "// c\n") == 1);
}

TEST_CASE("comment markers inside literals are not comments")
{
  CHECK(countOf("src/a.cc", "auto s = \"// x\";\nauto r = R\"(/* y */)\";\n") ==
        0);
}

TEST_CASE("a scan failure is reported with its line")
{
  const auto violations = checkComments("src/a.cc", "int a;\n/* open\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().line == 2);
  CHECK(violations.front().message == "Unterminated block comment");
}

TEST_CASE("files that are neither C++ nor CMake are not checked")
{
  CHECK(countOf("docs/a.md", "# heading\n// x\n") == 0);
  CHECK(countOf("README.md", "# a\n") == 0);
}

TEST_CASE("a hash comment in CMake is reported on its line")
{
  const auto violations =
      checkComments("CMakeLists.txt", "project(a)\nset(A 1) # note\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "CMakeLists.txt");
  CHECK(violations.front().line == 2);
}

TEST_CASE("a CMake module file is checked for hash comments")
{
  CHECK(countOf("cmake/nacar-x.cmake", "# note\n") == 1);
}

TEST_CASE("a hash inside a quoted CMake argument is not a comment")
{
  CHECK(cmakeComments("set(A \"#not a comment\")\n").empty());
}

TEST_CASE("an escaped quote in a CMake argument keeps the argument open")
{
  CHECK(cmakeComments("set(A \"a\\\"#b\")\n").empty());
}

TEST_CASE("a quoted CMake argument may span lines and keeps counting lines")
{
  CHECK(cmakeComments("set(A \"a\n#b\")\n# c\n") ==
        std::vector<Comment>{Comment{.line = 3, .endLine = 3}});
}

TEST_CASE(
    "an escaped newline inside a quoted CMake argument keeps counting lines")
{
  CHECK(cmakeComments("set(A \"a\\\n#b\")\n# c\n") ==
        std::vector<Comment>{Comment{.line = 3, .endLine = 3}});
}

TEST_CASE("a quoted CMake argument that ends the file is not a comment")
{
  CHECK(cmakeComments("set(A \"x\\").empty());
  CHECK(cmakeComments("set(A \"x").empty());
}

TEST_CASE("a hash inside a CMake bracket argument is not a comment")
{
  CHECK(cmakeComments("set(A [[#x]])\n").empty());
  CHECK(cmakeComments("set(A [==[ # ]==])\n").empty());
}

TEST_CASE("an unterminated CMake bracket argument runs to the end of the file")
{
  CHECK(cmakeComments("set(A [[ # x\n").empty());
}

TEST_CASE("a bracket comment is reported across its lines")
{
  CHECK(cmakeComments("#[[ a\n b\n]]\nset(A 1)\n") ==
        std::vector<Comment>{Comment{.line = 1, .endLine = 3}});
}

TEST_CASE("a bracket comment with an equals level is reported")
{
  CHECK(cmakeComments("#[==[ a ]==] x\n") ==
        std::vector<Comment>{Comment{.line = 1, .endLine = 1}});
}

TEST_CASE("an unterminated bracket comment is reported up to the end")
{
  CHECK(cmakeComments("#[[ a\nb\n") ==
        std::vector<Comment>{Comment{.line = 1, .endLine = 3}});
}

TEST_CASE("a bracket opener with a missing second bracket is not a bracket")
{
  CHECK(cmakeComments("set(A [=x])\n# c\n") ==
        std::vector<Comment>{Comment{.line = 2, .endLine = 2}});
  CHECK(cmakeComments("set(A [x])\n# c\n") ==
        std::vector<Comment>{Comment{.line = 2, .endLine = 2}});
}

TEST_CASE("an escaped hash in a CMake unquoted argument is not a comment")
{
  CHECK(cmakeComments("set(A \\#x)\n").empty());
}

TEST_CASE("a backslash at the end of a CMake file is ignored")
{
  CHECK(cmakeComments("set(A 1)\\").empty());
}

TEST_CASE("a CMake line comment at the end of the file is reported")
{
  CHECK(cmakeComments("set(A 1) # last") ==
        std::vector<Comment>{Comment{.line = 1, .endLine = 1}});
}

TEST_CASE("an escaped newline in an unquoted CMake argument joins lines")
{
  CHECK(cmakeComments("set(A \\\n 1)\n# c\n") ==
        std::vector<Comment>{Comment{.line = 3, .endLine = 3}});
}

TEST_CASE("a clean CMake file has no comments")
{
  CHECK(countOf("CMakeLists.txt",
                "project(nacar VERSION 0.1.0)\nset(A \"#x\")\n") == 0);
}

TEST_CASE("comments are reported with the violation path")
{
  const auto violations = checkComments("tools/gates/main.cc", "// x\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "tools/gates/main.cc",
                  .line = 1,
                  .message =
                      "comment not allowed; documentation lives in docs/"});
}

TEST_CASE("a hash at the end of a CMake file is an empty comment")
{
  CHECK(cmakeComments("#") ==
        std::vector<Comment>{Comment{.line = 1, .endLine = 1}});
}

TEST_CASE(
    "a CMake bracket opener at the end of a file is not a bracket argument")
{
  CHECK(cmakeComments("set(A [=").empty());
  CHECK(cmakeComments("[=").empty());
}
