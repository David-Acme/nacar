#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>

namespace
{
constexpr nacar::ErrorDefinition FIRST_ERROR{.code = "test.first",
                                             .message = "First failure"};
constexpr nacar::ErrorDefinition SECOND_ERROR{.code = "test.second",
                                              .message = "Second failure"};
}

TEST_CASE("is matches only the same error definition")
{
  const auto error = nacar::fail(FIRST_ERROR, "detail").value();

  CHECK(nacar::is(error, FIRST_ERROR));
  CHECK_FALSE(nacar::is(error, SECOND_ERROR));
}

TEST_CASE("is is false for an error without a definition")
{
  CHECK_FALSE(nacar::is(nacar::Error{}, FIRST_ERROR));
}

TEST_CASE("fail stores the definition and the detail")
{
  const auto error = nacar::fail(FIRST_ERROR, "disk full").value();

  CHECK(error.definition == &FIRST_ERROR);
  CHECK(error.detail == "disk full");
}

TEST_CASE("fail leaves the detail empty when none is given")
{
  const auto error = nacar::fail(FIRST_ERROR).value();

  CHECK(error.detail.empty());
}

namespace
{
constexpr nacar::ErrorDefinition SAME_TEXT_ERROR{.code = "test.first",
                                                 .message = "First failure"};
}

TEST_CASE("Error equality compares the definition by address")
{
  const auto base = nacar::Error{.definition = &FIRST_ERROR,
                                 .detail = "detail",
                                 .fields = {}};

  CHECK(base == nacar::Error{.definition = &FIRST_ERROR,
                             .detail = "detail",
                             .fields = {}});
  CHECK(base != nacar::Error{.definition = &SECOND_ERROR,
                             .detail = "detail",
                             .fields = {}});
  CHECK(base != nacar::Error{.definition = &SAME_TEXT_ERROR,
                             .detail = "detail",
                             .fields = {}});
}

TEST_CASE("Error equality compares the detail")
{
  const auto base = nacar::Error{.definition = &FIRST_ERROR,
                                 .detail = "detail",
                                 .fields = {}};

  CHECK(base != nacar::Error{.definition = &FIRST_ERROR,
                             .detail = "other",
                             .fields = {}});
}

TEST_CASE("Error equality compares the field errors")
{
  const auto base =
      nacar::Error{.definition = &FIRST_ERROR,
                   .detail = "detail",
                   .fields = {nacar::FieldError{.field = "lines[2].amount",
                                                .rule = &SECOND_ERROR}}};

  CHECK(base ==
        nacar::Error{.definition = &FIRST_ERROR,
                     .detail = "detail",
                     .fields = {nacar::FieldError{.field = "lines[2].amount",
                                                  .rule = &SECOND_ERROR}}});
  CHECK(base != nacar::Error{.definition = &FIRST_ERROR,
                             .detail = "detail",
                             .fields = {}});
  CHECK(base !=
        nacar::Error{.definition = &FIRST_ERROR,
                     .detail = "detail",
                     .fields = {nacar::FieldError{.field = "lines[3].amount",
                                                  .rule = &SECOND_ERROR}}});
  CHECK(base !=
        nacar::Error{.definition = &FIRST_ERROR,
                     .detail = "detail",
                     .fields = {nacar::FieldError{.field = "lines[2].amount",
                                                  .rule = &FIRST_ERROR}}});
}

TEST_CASE("FieldError equality compares the field path and the rule")
{
  const auto base = nacar::FieldError{.field = "name", .rule = &FIRST_ERROR};

  CHECK(base == nacar::FieldError{.field = "name", .rule = &FIRST_ERROR});
  CHECK(base != nacar::FieldError{.field = "other", .rule = &FIRST_ERROR});
  CHECK(base != nacar::FieldError{.field = "name", .rule = &SECOND_ERROR});
  CHECK(base != nacar::FieldError{.field = "name", .rule = nullptr});
}

TEST_CASE("ErrorDefinition equality compares its code and message")
{
  CHECK(FIRST_ERROR == FIRST_ERROR);
  CHECK(FIRST_ERROR == SAME_TEXT_ERROR);
  CHECK(FIRST_ERROR != SECOND_ERROR);
  CHECK(FIRST_ERROR !=
        nacar::ErrorDefinition{.code = "test.first", .message = "Other text"});
}

TEST_CASE("fail stores a definition that compares equal to the same error")
{
  const auto error = nacar::fail(FIRST_ERROR, "detail").value();

  CHECK(error == nacar::Error{.definition = &FIRST_ERROR,
                              .detail = "detail",
                              .fields = {}});
}
