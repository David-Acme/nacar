#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <gates/source-scanner.hxx>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <vector>
#include <gates/gate-errors.hxx>

namespace
{
using nacar::gates::Comment;
using nacar::gates::TokenKind;

std::vector<Comment> commentsOf(std::string_view text)
{
  return nacar::gates::scanSource(text).value().comments;
}
}

TEST_CASE("comment markers inside a string are code")
{
  CHECK(commentsOf("auto s = \"// not a comment\";\n").empty());
  CHECK(commentsOf("auto s = \"/* not a comment\";\n").empty());
  CHECK(commentsOf("auto s = \"//\";\n").empty());
}

TEST_CASE("a raw string hides block comment markers")
{
  CHECK(commentsOf("auto s = R\"(/* x */)\";\n").empty());
}

TEST_CASE("a raw string with a custom delimiter ends only at its delimiter")
{
  const auto text = std::string{"auto s = R\"x( ) \" // y )x\";\n"} +
                    "// real\n";

  const auto comments = commentsOf(text);

  REQUIRE(comments.size() == 1);
  CHECK(comments.front() == Comment{.line = 2, .endLine = 2});
}

TEST_CASE("a slash character literal is code")
{
  CHECK(commentsOf("char c = '/';\n").empty());
  CHECK(commentsOf("char c = '*';\n").empty());
}

TEST_CASE("an escaped quote character literal does not open a string")
{
  const auto comments = commentsOf("char c = '\\''; // c\n");

  REQUIRE(comments.size() == 1);
  CHECK(comments.front() == Comment{.line = 1, .endLine = 1});
}

TEST_CASE("a backslash character literal closes before the comment")
{
  REQUIRE(commentsOf("char c = '\\\\'; // c\n").size() == 1);
}

TEST_CASE("a digit separator is not a character literal")
{
  const auto scanned = nacar::gates::scanSource("int n = 1'000; // c\n").value();

  CHECK(scanned.code.find("1'000") != std::string::npos);
  REQUIRE(scanned.comments.size() == 1);
  CHECK(scanned.comments.front() == Comment{.line = 1, .endLine = 1});
}

TEST_CASE("a hexadecimal digit separator is not a character literal")
{
  CHECK(commentsOf("int n = 0xFF'FF; // c\n").size() == 1);
}

TEST_CASE("a line comment is reported on its own line")
{
  const auto comments = commentsOf("int a;\nint b; // note\n");

  REQUIRE(comments.size() == 1);
  CHECK(comments.front() == Comment{.line = 2, .endLine = 2});
}

TEST_CASE("a multi-line block comment reports its first and last lines")
{
  const auto comments = commentsOf("/* a\n b\n c */ int x;\n");

  REQUIRE(comments.size() == 1);
  CHECK(comments.front() == Comment{.line = 1, .endLine = 3});
}

TEST_CASE("a block comment with a raw string opener inside ends at its closer")
{
  const auto comments = commentsOf("/* R\"( */ int x; // c\n");

  REQUIRE(comments.size() == 2);
  CHECK(comments[0] == Comment{.line = 1, .endLine = 1});
  CHECK(comments[1] == Comment{.line = 1, .endLine = 1});
}

TEST_CASE("a backslash newline extends a line comment onto the next line")
{
  const auto comments = commentsOf("// a \\\n still comment\nint x;\n");

  REQUIRE(comments.size() == 1);
  CHECK(comments.front() == Comment{.line = 1, .endLine = 2});
}

TEST_CASE("a backslash newline can split the opener of a block comment")
{
  const auto comments = commentsOf("/\\\n* c */ int x;\n");

  REQUIRE(comments.size() == 1);
  CHECK(comments.front() == Comment{.line = 1, .endLine = 2});
}

TEST_CASE("a backslash newline can form a line comment opener")
{
  CHECK(commentsOf("/\\\n/ c\nint x;\n").size() == 1);
}

TEST_CASE("a backslash newline in a string keeps the string open")
{
  CHECK(commentsOf("auto s = \"a\\\n// not a comment\";\n").empty());
}

TEST_CASE("a backslash newline in a raw string is kept as content")
{
  const auto comments = commentsOf("auto s = R\"(x\\\n)\"; // c\n");

  REQUIRE(comments.size() == 1);
  CHECK(comments.front() == Comment{.line = 2, .endLine = 2});
}

TEST_CASE("CRLF line endings keep line numbers")
{
  const auto comments = commentsOf("int a;\r\n// c\r\n");

  REQUIRE(comments.size() == 1);
  CHECK(comments.front() == Comment{.line = 2, .endLine = 2});
}

TEST_CASE("an escaped quote inside a string does not end it")
{
  CHECK(commentsOf("auto s = \"a\\\"b\"; // c\n").size() == 1);
}

TEST_CASE("encoding prefixes produce literals that hide comment markers")
{
  const auto text = std::string{"auto a = u8\"/*\"; auto b = L'/';"} +
                    " auto c = U\"//\"; auto d = u\"x\";" +
                    " auto e = R\"(/)\";\n";

  CHECK(commentsOf(text).empty());
}

TEST_CASE("an identifier ending in R is not a raw string prefix")
{
  const auto comments = commentsOf("auto s = myR\"/*\"; // c\n");

  REQUIRE(comments.size() == 1);
  CHECK(comments.front() == Comment{.line = 1, .endLine = 1});
}

TEST_CASE("a comment between two words separates them as tokens")
{
  const auto tokens = nacar::gates::tokenize(
      nacar::gates::scanSource("a/**/b\n").value().code);

  REQUIRE(tokens.size() == 3);
  CHECK(tokens[0].text == "a");
  CHECK(tokens[1].text == "b");
}

TEST_CASE("a backslash newline inside an identifier keeps the identifier whole")
{
  const auto tokens = nacar::gates::tokenize(
      nacar::gates::scanSource("pri\\\nntf(x);\n").value().code);

  REQUIRE(!tokens.empty());
  CHECK(tokens[0].text == "printf");
  CHECK(tokens[0].line == 1);
}

TEST_CASE("a backslash newline before a token keeps the token line number")
{
  const auto tokens = nacar::gates::tokenize(
      nacar::gates::scanSource("a\n\\\nb\n").value().code);

  REQUIRE(tokens.size() == 4);
  CHECK(tokens[2].text == "b");
  CHECK(tokens[2].line == 3);
}

TEST_CASE("a multi-line raw string keeps the line number of the next token")
{
  const auto tokens = nacar::gates::tokenize(
      nacar::gates::scanSource("auto s = R\"(a\nb\nc)\"; int x;\n").value().code);

  REQUIRE(tokens.back().kind == TokenKind::endOfLine);
  CHECK(tokens[tokens.size() - 3].text == "x");
  CHECK(tokens[tokens.size() - 3].line == 3);
}

TEST_CASE("an include header name keeps comment-like text as code")
{
  const auto scanned = nacar::gates::scanSource("#include <a//b.h>\nint x;\n");

  REQUIRE(scanned.has_value());
  CHECK(scanned->comments.empty());
  CHECK(scanned->code.find("<a//b.h>") != std::string::npos);
}

TEST_CASE("an include header name in quotes keeps comment-like text as code")
{
  CHECK(commentsOf("#include \"x/*y\"\nint x;\n").empty());
}

TEST_CASE("a hash that does not start a line is not a directive")
{
  CHECK(commentsOf("int a; #include <x//y>\n").size() == 1);
}

TEST_CASE("an unterminated block comment is an error on its first line")
{
  const auto result = nacar::gates::scanSource("int a;\n/* abc\n");

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNTERMINATED_COMMENT));
  CHECK(nacar::gates::errorLine(result.error()) == 2);
}

TEST_CASE("an unterminated string literal is an error")
{
  const auto result = nacar::gates::scanSource("auto s = \"abc\nint x;\n");

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNTERMINATED_LITERAL));
  CHECK(nacar::gates::errorLine(result.error()) == 1);
}

TEST_CASE("an unterminated character literal is an error")
{
  CHECK(!nacar::gates::scanSource("char c = '\n").has_value());
}

TEST_CASE("a string ending in a lone backslash at end of input is an error")
{
  CHECK(!nacar::gates::scanSource("auto s = \"abc\\").has_value());
}

TEST_CASE("an unterminated raw string is an error")
{
  const auto result = nacar::gates::scanSource("auto s = R\"(abc\n");

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNTERMINATED_LITERAL));
}

TEST_CASE("a raw delimiter longer than sixteen characters is an error")
{
  const auto result =
      nacar::gates::scanSource("auto s = R\"12345678901234567(x)12345678901234567\";\n");

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::INVALID_RAW_DELIMITER));
}

TEST_CASE("a raw delimiter of sixteen characters is accepted")
{
  CHECK(nacar::gates::scanSource("auto s = R\"1234567890123456(x)1234567890123456\";\n").has_value());
}

TEST_CASE("a raw delimiter containing a space is an error")
{
  CHECK(nacar::is(nacar::gates::scanSource("auto s = R\"a b(x)a b\";\n").error(),
                  nacar::gate_errors::INVALID_RAW_DELIMITER));
}

TEST_CASE("a raw delimiter containing a backslash is an error")
{
  CHECK(!nacar::gates::scanSource("auto s = R\"a\\b(x)a\\b\";\n").has_value());
}

TEST_CASE("a raw delimiter that runs into a newline is an error")
{
  CHECK(nacar::is(nacar::gates::scanSource("auto s = R\"ab\nc\";\n").error(),
                  nacar::gate_errors::INVALID_RAW_DELIMITER));
}

TEST_CASE("a raw delimiter that reaches the end of input is an error")
{
  CHECK(nacar::is(nacar::gates::scanSource("auto s = R\"abc").error(),
                  nacar::gate_errors::INVALID_RAW_DELIMITER));
}

TEST_CASE("empty input produces empty code and no comments")
{
  const auto scanned = nacar::gates::scanSource("").value();

  CHECK(scanned.code.empty());
  CHECK(scanned.comments.empty());
}

TEST_CASE("a stray backslash that is not followed by a newline is punctuation")
{
  const auto tokens = nacar::gates::tokenize("a \\ b\n");

  REQUIRE(tokens.size() == 4);
  CHECK(tokens[1].kind == TokenKind::punctuator);
  CHECK(tokens[1].text == "\\");
}

TEST_CASE("a backslash at the end of input is kept without a crash")
{
  CHECK(nacar::gates::scanSource("x\\\n").has_value());
}

TEST_CASE("tokenize keeps identifiers with non ascii bytes whole")
{
  const auto tokens = nacar::gates::tokenize("int \xC3\xB1printf;\n");

  REQUIRE(tokens.size() >= 2);
  CHECK(tokens[1].text == "\xC3\xB1printf");
}

TEST_CASE("tokenize reports end of line tokens with their line")
{
  const auto tokens = nacar::gates::tokenize("a\n");

  REQUIRE(tokens.size() == 2);
  CHECK(tokens[0] == nacar::gates::Token{.kind = TokenKind::identifier,
                                         .text = "a",
                                         .line = 1});
  CHECK(tokens[1].kind == TokenKind::endOfLine);
  CHECK(tokens[1].line == 1);
}

TEST_CASE("tokenize keeps a digit separated number as one token")
{
  const auto tokens = nacar::gates::tokenize("1'000'000 2\n");

  REQUIRE(tokens.size() >= 2);
  CHECK(tokens[0].kind == TokenKind::number);
  CHECK(tokens[0].text == "1'000'000");
}

TEST_CASE("tokenize keeps an exponent with its sign in one number")
{
  const auto tokens = nacar::gates::tokenize("1e+5 x\n");

  REQUIRE(!tokens.empty());
  CHECK(tokens[0].text == "1e+5");
}

TEST_CASE("tokenize reads a leading dot followed by a digit as a number")
{
  const auto tokens = nacar::gates::tokenize(".5\n");

  REQUIRE(!tokens.empty());
  CHECK(tokens[0].kind == TokenKind::number);
  CHECK(tokens[0].text == ".5");
}

TEST_CASE("tokenize returns a string placeholder as one literal token")
{
  const auto tokens = nacar::gates::tokenize("\"\" ''\n");

  REQUIRE(tokens.size() == 3);
  CHECK(tokens[0].kind == TokenKind::literal);
  CHECK(tokens[1].kind == TokenKind::literal);
}

TEST_CASE("tokenize keeps a directive dot as punctuation")
{
  const auto tokens = nacar::gates::tokenize("a.b\n");

  REQUIRE(tokens.size() == 4);
  CHECK(tokens[1].kind == TokenKind::punctuator);
}

TEST_CASE("errorLine returns zero when the detail is not a line number")
{
  const auto error = nacar::Error{.definition = &nacar::gate_errors::UNREADABLE_FILE,
                                  .detail = "not a number",
                                  .fields = {}};

  CHECK(nacar::gates::errorLine(error) == 0);
}

TEST_CASE("errorLine returns zero for an empty detail")
{
  CHECK(nacar::gates::errorLine(nacar::Error{}) == 0);
}
