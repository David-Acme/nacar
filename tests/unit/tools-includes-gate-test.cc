#include "gates/includes-gate.hxx"
#include "gates/violation.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <vector>

namespace
{
using nacar::gates::checkIncludes;
using nacar::gates::IncludeFile;
using nacar::gates::Violation;

std::vector<Violation> checkFiles(const std::vector<IncludeFile>& files)
{
  return checkIncludes(files);
}

std::size_t countOf(const std::vector<IncludeFile>& files)
{
  return checkFiles(files).size();
}

std::string messageOf(const std::vector<IncludeFile>& files)
{
  const auto violations = checkFiles(files);
  return violations.empty() ? std::string{} : violations.front().message;
}
}

TEST_CASE("a public include that exists under include/nacar passes")
{
  CHECK(countOf({{.path = "include/nacar/a.hxx",
                  .text = "#include <nacar/b.hxx>\n"},
                 {.path = "include/nacar/b.hxx", .text = ""}}) == 0);
}

TEST_CASE("a public include with no header under include/nacar is reported")
{
  const auto violations =
      checkFiles({{.path = "include/nacar/a.hxx",
                   .text = "int x;\n#include <nacar/missing.hxx>\n"}});

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "include/nacar/a.hxx");
  CHECK(violations.front().line == 2);
  CHECK(violations.front().message ==
        "<nacar/missing.hxx> is not a public header under include/");
}

TEST_CASE("the generated log configuration header is a known public header")
{
  CHECK(countOf({{.path = "include/nacar/base/log/log.hxx",
                  .text = "#include <nacar/base/log/log-config.hxx>\n"}}) == 0);
}

TEST_CASE("the generated quoted headers are allowed from src")
{
  CHECK(countOf({{.path = "src/base/time/tz-source.cc",
                  .text = "#include \"tzdata-config.hxx\"\n"}}) == 0);
  CHECK(countOf({{.path = "tests/unit/base-json-suite-test.cc",
                  .text = "#include \"embedded-file.hxx\"\n"
                          "#include \"jsonTestSuiteFiles.hxx\"\n"}}) == 0);
  CHECK(countOf({{.path = "tests/unit/base-locale-plural-samples-test.cc",
                  .text = "#include \"cldrPluralSampleFiles.hxx\"\n"}}) == 0);
  CHECK(countOf({{.path = "tests/unit/tools-plurals-test.cc",
                  .text = "#include \"cldrPluralToolFiles.hxx\"\n"}}) == 0);
}

TEST_CASE("a quoted include that is not a known generated header is reported")
{
  CHECK(messageOf({{.path = "src/a.cc",
                    .text = "#include \"config-unknown.hxx\"\n"}}) ==
        "quoted include \"config-unknown.hxx\" does not resolve from the "
        "allowed roots");
}

TEST_CASE("a third-party or system angle include passes")
{
  CHECK(countOf({{.path = "src/a.cc",
                  .text = "#include <tl/expected.hpp>\n#include <vector>\n"
                          "#include <windows.h>\n"}}) == 0);
}

TEST_CASE("an angle include of a private header is reported")
{
  CHECK(messageOf({{.path = "src/a.cc", .text = "#include <base/y.hxx>\n"},
                   {.path = "src/base/y.hxx", .text = ""}}) ==
        "<base/y.hxx> is a private header, include it with quotes");
}

TEST_CASE("an angle include of a tool or test support header is reported")
{
  CHECK(countOf({{.path = "tests/unit/a-test.cc",
                  .text = "#include <gates/h.hxx>\n"},
                 {.path = "tools/gates/h.hxx", .text = ""}}) == 1);
  CHECK(countOf({{.path = "tests/unit/a-test.cc",
                  .text = "#include <tz-bytes.hxx>\n"},
                 {.path = "tests/support/tz-bytes.hxx", .text = ""}}) == 1);
}

TEST_CASE("a header under include/ must not use a quoted include")
{
  CHECK(messageOf(
            {{.path = "include/nacar/a.hxx", .text = "#include \"b.hxx\"\n"},
             {.path = "include/nacar/b.hxx", .text = ""}}) ==
        "a header under include/ must not use quoted includes");
}

TEST_CASE("a header under include/ must not use an angle include of src")
{
  CHECK(countOf(
            {{.path = "include/nacar/a.hxx", .text = "#include <base/y.hxx>\n"},
             {.path = "src/base/y.hxx", .text = ""}}) == 1);
}

TEST_CASE("a quoted include of a public header is reported")
{
  CHECK(messageOf({{.path = "src/a.cc", .text = "#include \"nacar/b.hxx\"\n"},
                   {.path = "include/nacar/b.hxx", .text = ""}}) ==
        "\"nacar/b.hxx\" is a public header, include it with angle brackets");
}

TEST_CASE("a quoted include resolves from the src root")
{
  CHECK(countOf({{.path = "src/a.cc", .text = "#include \"base/y.hxx\"\n"},
                 {.path = "src/base/y.hxx", .text = ""}}) == 0);
  CHECK(
      countOf({{.path = "src/base/x/a.cc", .text = "#include \"base/y.hxx\"\n"},
               {.path = "src/base/y.hxx", .text = ""}}) == 0);
}

TEST_CASE("a quoted sibling include that is not under a root is reported")
{
  CHECK(messageOf({{.path = "src/base/a.cc", .text = "#include \"y.hxx\"\n"},
                   {.path = "src/base/y.hxx", .text = ""}}) ==
        "quoted include \"y.hxx\" does not resolve from the allowed roots");
}

TEST_CASE("a quoted include that a same-directory file shadows is reported")
{
  CHECK(messageOf({{.path = "src/base/a.cc", .text = "#include \"x.hxx\"\n"},
                   {.path = "src/x.hxx", .text = ""},
                   {.path = "src/base/x.hxx", .text = ""}}) ==
        "quoted include \"x.hxx\" resolves from the including directory first");
}

TEST_CASE("a quoted include of a missing src header is reported")
{
  CHECK(messageOf({{.path = "src/a.cc",
                    .text = "#include \"base/missing.hxx\"\n"}}) ==
        "quoted include \"base/missing.hxx\" does not resolve from the allowed "
        "roots");
}

TEST_CASE("a tool source may include src and its own tools root")
{
  CHECK(
      countOf({{.path = "tools/gates/a.cc",
                .text = "#include \"base/y.hxx\"\n#include \"gates/h.hxx\"\n"},
               {.path = "src/base/y.hxx", .text = ""},
               {.path = "tools/gates/h.hxx", .text = ""}}) == 0);
}

TEST_CASE("src may not include a tool header")
{
  CHECK(countOf({{.path = "src/a.cc", .text = "#include \"gates/h.hxx\"\n"},
                 {.path = "tools/gates/h.hxx", .text = ""}}) == 1);
}

TEST_CASE("a test may include src, tools and the test support roots")
{
  CHECK(countOf({{.path = "tests/unit/a-test.cc",
                  .text = "#include \"base/y.hxx\"\n"
                          "#include \"gates/h.hxx\"\n"
                          "#include \"property.hxx\"\n"},
                 {.path = "src/base/y.hxx", .text = ""},
                 {.path = "tools/gates/h.hxx", .text = ""},
                 {.path = "tests/support/property.hxx", .text = ""}}) == 0);
}

TEST_CASE("a quoted include outside src, tools and tests is reported")
{
  CHECK(
      messageOf({{.path = "examples/app/a.cc", .text = "#include \"b.hxx\"\n"},
                 {.path = "examples/app/b.hxx", .text = ""}}) ==
      "quoted includes are only allowed under src/, tools/ and tests/");
}

TEST_CASE("an include path with a .. segment is reported in both forms")
{
  CHECK(messageOf(
            {{.path = "src/base/a.cc", .text = "#include \"../base/y.hxx\"\n"},
             {.path = "src/base/y.hxx", .text = ""}}) ==
        "include path must not use .. segments");
  CHECK(messageOf({{.path = "src/base/a.cc",
                    .text = "#include <../base/y.hxx>\n"}}) ==
        "include path must not use .. segments");
  CHECK(messageOf({{.path = "src/base/a.cc",
                    .text = "#include \"base/../y.hxx\"\n"}}) ==
        "include path must not use .. segments");
}

TEST_CASE("include_next is reported")
{
  CHECK(
      messageOf({{.path = "src/a.cc", .text = "#include_next <stdio.h>\n"}}) ==
      "#include_next is not allowed");
}

TEST_CASE("an include named by a macro is reported")
{
  CHECK(messageOf({{.path = "src/a.cc", .text = "#include HEADER\n"}}) ==
        "#include with a macro name is not allowed, name the header");
}

TEST_CASE("an include without a header name is reported")
{
  CHECK(messageOf({{.path = "src/a.cc", .text = "#include\n"}}) ==
        "#include needs a header name");
}

TEST_CASE("an include with an unterminated or trailing header is malformed")
{
  CHECK(messageOf({{.path = "src/a.cc", .text = "#include <base/y.hxx\n"}}) ==
        "malformed #include");
  CHECK(messageOf(
            {{.path = "src/a.cc", .text = "#include \"base/y.hxx\" extra\n"},
             {.path = "src/base/y.hxx", .text = ""}}) == "malformed #include");
}

TEST_CASE("an include reported on its own line keeps that line")
{
  const auto violations = checkFiles(
      {{.path = "src/a.cc", .text = "int a;\n\n#include \"missing.hxx\"\n"}});

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().line == 3);
}

TEST_CASE("a commented-out include is not an include")
{
  CHECK(countOf({{.path = "src/a.cc",
                  .text = "// #include \"missing.hxx\"\n"
                          "/* #include <nacar/missing.hxx> */\n"}}) == 0);
}

TEST_CASE("include text inside a string literal is not an include")
{
  CHECK(
      countOf(
          {{.path = "src/a.cc",
            .text = "const char* s = \"#include \\\"missing.hxx\\\"\";\n"}}) ==
      0);
}

TEST_CASE("a spaced hash and include are still an include")
{
  CHECK(countOf({{.path = "include/nacar/a.hxx",
                  .text = "#  include <nacar/b.hxx>\n"},
                 {.path = "include/nacar/b.hxx", .text = ""}}) == 0);
  CHECK(countOf({{.path = "include/nacar/a.hxx",
                  .text = "#  include <nacar/missing.hxx>\n"}}) == 1);
}

TEST_CASE("files that are not C++ and template headers are not scanned")
{
  CHECK(countOf({{.path = "src/base/log/CMakeLists.txt",
                  .text = "#include \"missing.hxx\"\n"},
                 {.path = "src/base/log/log-config.hxx.in",
                  .text = "#include \"missing.hxx\"\n"}}) == 0);
}

TEST_CASE("a scan error in a C++ file is reported")
{
  CHECK(messageOf({{.path = "src/a.cc", .text = "int x;\n/* open\n"}}) ==
        "Unterminated block comment");
}
