#include "gates/abi-gate.hxx"
#include "gates/gate-errors.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::gates::abiSignatures;
using nacar::gates::checkAbi;

constexpr auto BASE_HEADER = std::string_view{R"abi(#ifndef NACAR_X_H
#define NACAR_X_H
#include <stddef.h>
#if defined(_WIN32)
#define NACAR_API __declspec(dllexport)
#else
#define NACAR_API __attribute__((visibility("default")))
#endif
#ifdef __cplusplus
extern "C" {
#endif
struct nacar_str
{
  const char* data;
  size_t size;
};
enum nacar_status { NACAR_STATUS_OK = 0, NACAR_STATUS_FAILED, NACAR_STATUS_TIMEOUT = 7, NACAR_STATUS_CANCELLED, };
struct nacar_app;
NACAR_API struct nacar_str nacar_app_id(const struct nacar_app* app);
NACAR_API void nacar_app_destroy(struct nacar_app* app);
#ifdef __cplusplus
}
#endif
#endif
)abi"};

constexpr auto BASE_LIST = std::string_view{
    "enum nacar_status { NACAR_STATUS_OK = 0, NACAR_STATUS_FAILED = 1, "
    "NACAR_STATUS_TIMEOUT = 7, NACAR_STATUS_CANCELLED = 8 }\n"
    "struct nacar_app;\n"
    "struct nacar_str nacar_app_id(const struct nacar_app* app)\n"
    "struct nacar_str { const char* data; size_t size; }\n"
    "void nacar_app_destroy(struct nacar_app* app)\n"};

struct WithReplacedSpec
{
  std::string text;
  std::string_view from;
  std::string_view to;
};

std::string withReplaced(WithReplacedSpec spec)
{
  const auto at = spec.text.find(spec.from);
  REQUIRE(at != std::string::npos);
  spec.text.replace(at, spec.from.size(), spec.to);
  return spec.text;
}

bool isUnsupported(const nacar::Error& error)
{
  return nacar::is(error, nacar::gate_errors::UNSUPPORTED_DECLARATION);
}
}

TEST_CASE("a header that matches its list has no violations")
{
  CHECK(checkAbi(BASE_HEADER, BASE_LIST).empty());
}

TEST_CASE("spacing, line breaks and comments do not change a declaration")
{
  const auto header = std::string_view{
      "struct nacar_str\n{ const char *data ;\n  size_t\n size; }; /* note */\n"
      "enum nacar_status { NACAR_STATUS_OK = 0, NACAR_STATUS_FAILED = 1,\n"
      "  NACAR_STATUS_TIMEOUT = 7, NACAR_STATUS_CANCELLED = 8 };\n"
      "struct nacar_app ;\n"
      "NACAR_API   struct nacar_str\n  nacar_app_id (\n const struct nacar_app "
      "*app ) ;\n"
      "NACAR_API void nacar_app_destroy(struct nacar_app* app);\n"};

  CHECK(checkAbi(header, BASE_LIST).empty());
}

TEST_CASE("a removed function is reported on its list line")
{
  const auto header = withReplaced(WithReplacedSpec{
      .text = std::string{BASE_HEADER},
      .from = "NACAR_API void nacar_app_destroy(struct nacar_app* app);\n",
      .to = ""});
  const auto violations = checkAbi(header, BASE_LIST);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "abi/nacar.abi");
  CHECK(violations.front().line == 5);
  CHECK(violations.front().message ==
        "removed or changed, missing from nacar.h: "
        "void nacar_app_destroy(struct nacar_app* app)");
}

TEST_CASE("a changed parameter type fails on the list line and the header line")
{
  const auto header = withReplaced(
      WithReplacedSpec{.text = std::string{BASE_HEADER},
                       .from = "void nacar_app_destroy(struct",
                       .to = "void nacar_app_destroy(const struct"});
  const auto violations = checkAbi(header, BASE_LIST);

  REQUIRE(violations.size() == 2);
  CHECK(violations[0].path == "abi/nacar.abi");
  CHECK(violations[0].line == 5);
  CHECK(violations[1].path == "include/nacar/nacar.h");
  CHECK(violations[1].line == 20);
  CHECK(violations[1].message.ends_with(
      "void nacar_app_destroy(const struct nacar_app* app)"));
}

TEST_CASE("a changed return type fails on the list line and the header line")
{
  const auto header = withReplaced(
      WithReplacedSpec{.text = std::string{BASE_HEADER},
                       .from = "NACAR_API struct nacar_str nacar_app_id",
                       .to = "NACAR_API const char* nacar_app_id"});
  const auto violations = checkAbi(header, BASE_LIST);

  REQUIRE(violations.size() == 2);
  CHECK(violations[0].message.ends_with(
      "struct nacar_str nacar_app_id(const struct nacar_app* app)"));
  CHECK(violations[1].message.ends_with(
      "const char* nacar_app_id(const struct nacar_app* app)"));
}

TEST_CASE("a reordered struct field is a change")
{
  const auto header = withReplaced(
      WithReplacedSpec{.text = std::string{BASE_HEADER},
                       .from = "  const char* data;\n  size_t size;\n",
                       .to = "  size_t size;\n  const char* data;\n"});
  const auto violations = checkAbi(header, BASE_LIST);

  REQUIRE(violations.size() == 2);
  CHECK(violations[0].line == 4);
  CHECK(violations[1].message.ends_with(
      "struct nacar_str { size_t size; const char* data; }"));
}

TEST_CASE("a changed enum value is a change")
{
  const auto header =
      withReplaced(WithReplacedSpec{.text = std::string{BASE_HEADER},
                                    .from = "NACAR_STATUS_TIMEOUT = 7",
                                    .to = "NACAR_STATUS_TIMEOUT = 9"});
  const auto violations = checkAbi(header, BASE_LIST);

  REQUIRE(violations.size() == 2);
  CHECK(violations[0].line == 1);
  CHECK(violations[1].message.ends_with(
      "NACAR_STATUS_TIMEOUT = 9, NACAR_STATUS_CANCELLED = 10 }"));
}

TEST_CASE("an added function fails on its header line and says where to add it")
{
  const auto header =
      std::string{BASE_HEADER} +
      "NACAR_API int32_t nacar_app_count(const struct nacar_app* app);\n";
  const auto violations = checkAbi(header, BASE_LIST);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "include/nacar/nacar.h");
  CHECK(violations.front().line == 25);
  CHECK(violations.front().message ==
        "added or changed, not in abi/nacar.abi (add this line there, see "
        "docs/reference/gates/abi.md): int32_t nacar_app_count(const struct "
        "nacar_app* app)");
}

TEST_CASE("blank lines and CRLF line endings in the list are ignored")
{
  const auto list = std::string_view{
      "struct nacar_app;\r\n\n"
      "struct nacar_str nacar_app_id(const struct nacar_app* app)\r\n"};
  const auto header =
      std::string_view{"struct nacar_app;\n"
                       "NACAR_API struct nacar_str nacar_app_id(const struct "
                       "nacar_app* app);\n"};

  CHECK(checkAbi(header, list).empty());
}

TEST_CASE("an enum without explicit values lists the values it implies")
{
  const auto result =
      abiSignatures("enum e { A, B = 5, C, D = -2, E = 0x10, F, };\n");

  REQUIRE(result.has_value());
  REQUIRE(result->size() == 1);
  CHECK(result->front().line == 1);
  CHECK(result->front().text ==
        "enum e { A = 0, B = 5, C = 6, D = -2, E = 16, F = 17 }");
}

TEST_CASE("a prototype keeps its parameter names and spells void as written")
{
  const auto result =
      abiSignatures("NACAR_API void f(void);\n"
                    "int g(const char*, unsigned int count);\n");

  REQUIRE(result.has_value());
  REQUIRE(result->size() == 2);
  CHECK(result->at(0).text == "void f(void)");
  CHECK(result->at(1).text == "int g(const char*, unsigned int count)");
}

TEST_CASE("an opaque struct tag is listed as a forward declaration")
{
  const auto result = abiSignatures("struct nacar_app ;\n");

  REQUIRE(result.has_value());
  CHECK(result->front().text == "struct nacar_app;");
}

TEST_CASE("a typedef is not supported and is reported on its line")
{
  const auto result = abiSignatures("\ntypedef struct a a;\n");

  REQUIRE(!result.has_value());
  CHECK(isUnsupported(result.error()));
  CHECK(result.error().detail == "2");

  const auto violations = checkAbi("\ntypedef struct a a;\n", BASE_LIST);
  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "include/nacar/nacar.h");
  CHECK(violations.front().line == 2);
}

TEST_CASE("declaration forms outside the supported set fail on their line")
{
  const auto cases = std::vector<std::string_view>{
      "struct a { char b[4]; };\n",
      "void f(void (*callback)(void));\n",
      "union u { int a; };\n",
      "int printf_like(const char* format, ...);\n",
      "enum e { A = 1 << 2 };\n",
      "enum e;\n",
      "extern int value;\n",
      "struct s { int a : 3; };\n",
      "enum e { A = 010 };\n",
      "int h(void) { return 0; }\n",
      "struct n { int a; } instance;\n",
  };
  for (const auto text : cases) {
    CAPTURE(text);
    const auto result = abiSignatures(text);
    REQUIRE(!result.has_value());
    CHECK(isUnsupported(result.error()));
    CHECK(result.error().detail == "1");
  }
}

TEST_CASE("an unterminated block comment is reported at the line it opens")
{
  const auto violations = checkAbi("int x;\n/* open\n", BASE_LIST);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "include/nacar/nacar.h");
  CHECK(violations.front().line == 2);
  CHECK(violations.front().message == "Unterminated block comment");
}
