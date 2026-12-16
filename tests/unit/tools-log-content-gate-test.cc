#include "gates/log-content-gate.hxx"
#include "gates/violation.hxx"

#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace
{
using nacar::gates::checkLogContent;
using nacar::gates::Violation;

constexpr auto CONTENT_NAMES =
    std::array<std::string_view, 16>{"text",      "userText", "content",
                                     "arguments", "answer",   "input",
                                     "query",     "body",     "value",
                                     "password",  "secret",   "token",
                                     "email",     "phone",    "address",
                                     "clipboard"};
constexpr auto GATED_LEVELS =
    std::array<std::string_view, 3>{"info", "warn", "error"};
constexpr auto FREE_LEVELS = std::array<std::string_view, 2>{"trace", "debug"};
constexpr auto ADVICE = "; content is logged at debug or dropped";

std::vector<Violation> check(std::string_view text)
{
  return checkLogContent("src/a.cc", text);
}

std::size_t countOf(std::string_view text)
{
  return check(text).size();
}

std::string logCall(std::string_view level, std::string_view arguments)
{
  return "nacar::log::" + std::string{level} + "(" + std::string{arguments} +
         ");\n";
}
}

TEST_CASE("each content name streamed at info warn or error is reported")
{
  for (const auto name : CONTENT_NAMES) {
    for (const auto level : GATED_LEVELS) {
      const auto text = logCall(level, "\"{}\", " + std::string{name});
      CAPTURE(name, level);
      CHECK(countOf(text) == 1);
    }
  }
}

TEST_CASE("trace and debug may stream every content name")
{
  for (const auto name : CONTENT_NAMES) {
    for (const auto level : FREE_LEVELS) {
      const auto text = logCall(level, "\"{}\", " + std::string{name});
      CAPTURE(name, level);
      CHECK(countOf(text) == 0);
    }
  }
}

TEST_CASE("the report names the call, the content and the advice")
{
  const auto violations = check("void f()\n{\n  nacar::log::warn(\"{}\", "
                                "userText);\n}\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "src/a.cc");
  CHECK(violations.front().line == 3);
  CHECK(violations.front().message ==
        std::string{"log::warn streams user content named userText"} + ADVICE);
}

TEST_CASE("several content names in one call are listed once, sorted")
{
  const auto violations =
      check(logCall("info", "\"{}{}{}{}\", value, text, text, value"));

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().message ==
        std::string{"log::info streams user content named text, value"} +
            ADVICE);
}

TEST_CASE("each offending call is reported on its own line")
{
  const auto violations =
      check("nacar::log::info(\"{}\", text);\nnacar::log::error(\"{}\", "
            "value);\n");

  REQUIRE(violations.size() == 2);
  CHECK(violations[0].line == 1);
  CHECK(violations[1].line == 2);
}

TEST_CASE("a content name in the format string literal is not an argument")
{
  CHECK(countOf(logCall("info", "\"text {} value\", 1")) == 0);
  CHECK(countOf(logCall("error", "\"password\"")) == 0);
  CHECK(countOf(logCall("warn", "\"{}\", 2")) == 0);
}

TEST_CASE("a name that only contains a content name is not that name")
{
  for (const auto name : {"context", "textual", "tokens_count",
                          "userTextBuffer", "Text", "TEXT", "texts"}) {
    CAPTURE(name);
    CHECK(countOf(logCall("info", name)) == 0);
  }
}

TEST_CASE("a call to a content name is a function call and not content")
{
  CHECK(countOf(logCall("info", "\"{}\", text()")) == 0);
  CHECK(countOf(logCall("info", "\"{}\", format(text())")) == 0);
}

TEST_CASE("a member access on content other than substr is not content")
{
  CHECK(countOf(logCall("info", "\"{}\", text.size()")) == 0);
  CHECK(countOf(logCall("info", "\"{}\", text.empty()")) == 0);
  CHECK(countOf(logCall("info", "\"{}\", text->size()")) == 0);
  CHECK(countOf(logCall("info", "\"{}\", user.text.size()")) == 0);
}

TEST_CASE("substr on content is content because it copies the content")
{
  CHECK(countOf(logCall("info", "\"{}\", text.substr(0, 4)")) == 1);
}

TEST_CASE("the last member of a member chain is content")
{
  CHECK(countOf(logCall("info", "\"{}\", user.text")) == 1);
  CHECK(countOf(logCall("info", "\"{}\", ticket->email")) == 1);
  CHECK(countOf(logCall("info", "\"{}\", form.field.value")) == 1);
}

TEST_CASE("content that is indexed or passed to another call is content")
{
  CHECK(countOf(logCall("info", "\"{}\", text[0]")) == 1);
  CHECK(countOf(logCall("info", "\"{}\", format(text)")) == 1);
  CHECK(countOf(logCall("warn", "\"{}\", size(text) + 1")) == 1);
}

TEST_CASE("a multi-line call reports the line of its name")
{
  const auto violations = check("void f()\n{\n  nacar::log::info(\"{}\",\n"
                                "    text);\n}\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().line == 3);
}

TEST_CASE("content on a later line of a multi-line call is found")
{
  const auto violations =
      check("nacar::log::info(\"{} {}\",\n  1,\n  2, text);\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().line == 1);
}

TEST_CASE("a call whose name is split from its parenthesis is still a call")
{
  const auto violations = check("nacar::log::info\n  (\"{}\", text);\n");

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().line == 1);
}

TEST_CASE("a closing parenthesis inside a string literal does not end the call")
{
  CHECK(countOf(logCall("info", "\"a ) b\", text")) == 1);
}

TEST_CASE(
    "an opening parenthesis inside a string literal does not hide content")
{
  CHECK(countOf(logCall("info", "\"(\", text")) == 1);
}

TEST_CASE("escaped quotes inside a string literal are skipped")
{
  CHECK(countOf(logCall("info", "\"say \\\"text\\\" )\", 1")) == 0);
  CHECK(countOf(logCall("info", "\"\\\\\", text")) == 1);
}

TEST_CASE("a character literal holding a parenthesis or a quote is skipped")
{
  CHECK(countOf(logCall("info", "\"{}\", ')', text")) == 1);
  CHECK(countOf(logCall("info", "\"{}\", '(', '\"'")) == 0);
}

TEST_CASE("a raw string literal hides its quotes, parentheses and names")
{
  CHECK(countOf(logCall("info", "R\"x(text \"value\" )x\", 1")) == 0);
  CHECK(countOf(logCall("info", "R\"(a)\", text")) == 1);
}

TEST_CASE("a double slash inside a string literal is not a comment")
{
  CHECK(countOf(logCall("info", "\"http://x\", text")) == 1);
}

TEST_CASE("a string literal with an encoding prefix is skipped")
{
  CHECK(countOf(logCall("info", "u8\"text {}\", 1")) == 0);
}

TEST_CASE("a using-declaration of a log call makes its name a log call")
{
  CHECK(countOf("using nacar::log::info;\nvoid f(int text)\n{\n  info(\"{}\", "
                "text);\n}\n") == 1);
  CHECK(countOf("using ::nacar::log::error;\nvoid f()\n{\n  error(\"{}\", "
                "text);\n}\n") == 1);
}

TEST_CASE("a using-declaration of another log call does not import the name")
{
  CHECK(countOf("using nacar::log::warn;\nvoid f()\n{\n  info(\"{}\", "
                "text);\n}\n") == 0);
}

TEST_CASE("a namespace alias of the log namespace qualifies the call")
{
  CHECK(countOf("namespace L = nacar::log;\nvoid f()\n{\n  L::error(\"{}\", "
                "text);\n}\n") == 1);
}

TEST_CASE("an alias of an alias of the log namespace qualifies the call")
{
  CHECK(countOf("namespace L = nacar::log;\nnamespace M = L;\nvoid f()\n{\n  "
                "M::info(\"{}\", text);\n}\n") == 1);
}

TEST_CASE("an alias of nacar qualifies log but not the names directly in it")
{
  CHECK(countOf("namespace N = nacar;\nvoid f()\n{\n  N::log::warn(\"{}\", "
                "text);\n  N::info(\"{}\", text);\n}\n") == 1);
}

TEST_CASE("a using namespace of nacar lets log qualify the call")
{
  CHECK(countOf("using namespace nacar;\nvoid f()\n{\n  log::info(\"{}\", "
                "text);\n}\n") == 1);
}

TEST_CASE("a using namespace of the log namespace makes its names bare calls")
{
  CHECK(countOf("using namespace nacar::log;\nvoid f()\n{\n  warn(\"{}\", "
                "text);\n}\n") == 1);
}

TEST_CASE("a using namespace of a log alias makes its names bare calls")
{
  CHECK(countOf("namespace L = nacar::log;\nusing namespace L;\nvoid f()\n{\n  "
                "info(\"{}\", text);\n}\n") == 1);
}

TEST_CASE("the log namespace itself makes its names bare calls in its file")
{
  CHECK(countOf("namespace nacar::log\n{\nvoid g(int text)\n{\n  error(\"{}\", "
                "text);\n}\n}\n") == 1);
}

TEST_CASE("a bare call without a log import is not a log call")
{
  CHECK(countOf("void f()\n{\n  info(\"{}\", text);\n}\n") == 0);
  CHECK(countOf("void f()\n{\n  other::info(\"{}\", text);\n}\n") == 0);
}

TEST_CASE("a member call named like a log call is not a log call")
{
  CHECK(countOf("using namespace nacar::log;\nvoid f(Logger& obj)\n{\n  "
                "obj.info(\"{}\", text);\n  obj->warn(\"{}\", text);\n}\n") ==
        0);
}

TEST_CASE("a global qualified name is not the imported log call")
{
  CHECK(countOf("using namespace nacar::log;\nvoid f()\n{\n  ::info(\"{}\", "
                "text);\n}\n") == 0);
}

TEST_CASE("a bare log call after a case label is checked")
{
  CHECK(countOf("using nacar::log::info;\nvoid f(int x)\n{\n  switch (x) {\n  "
                "case 1: info(\"{}\", text);\n  }\n}\n") == 1);
}

TEST_CASE("a bare log call after else is checked")
{
  CHECK(countOf("using nacar::log::info;\nvoid f(bool ok)\n{\n  if (ok) {\n  } "
                "else info(\"{}\", text);\n}\n") == 1);
}

TEST_CASE("a declaration or a definition of a log call is not checked")
{
  CHECK(countOf("void nacar::log::info(std::string text);\n") == 0);
  CHECK(
      countOf("namespace nacar::log\n{\ntemplate <typename... Args>\nvoid "
              "warn(fmt::format_string<Args...> format, Args&&... text)\n{\n}\n"
              "}\n") == 0);
}

TEST_CASE("a call with no arguments is clean")
{
  CHECK(countOf("nacar::log::info();\n") == 0);
}

TEST_CASE("a file that is neither C nor C++ is not checked")
{
  CHECK(checkLogContent("docs/a.md", logCall("info", "\"{}\", text")).empty());
  CHECK(checkLogContent("CMakeLists.txt", logCall("info", "\"{}\", text"))
            .empty());
}

TEST_CASE("headers and template files are checked")
{
  CHECK(checkLogContent("include/nacar/a.hxx", logCall("info", "\"{}\", text"))
            .size() == 1);
  CHECK(
      checkLogContent("src/a.hxx.in", logCall("info", "\"{}\", text")).size() ==
      1);
}

TEST_CASE("the path of a violation is the checked path")
{
  const auto violations =
      checkLogContent("src/base/a.cc", logCall("info", "\"{}\", text"));

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "src/base/a.cc");
}

TEST_CASE("a file the scanner rejects is left to the other gates")
{
  CHECK(countOf("nacar::log::info(\"abc, text);\n") == 0);
}
