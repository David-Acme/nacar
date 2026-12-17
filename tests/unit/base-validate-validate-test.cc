#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/base/validate/rules.hxx>
#include <nacar/base/validate/validate-errors.hxx>
#include <nacar/base/validate/validate.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
namespace errors = nacar::validate_errors;

struct Form
{
  std::string name;
  std::string email;
  int age = 0;
};

struct Line
{
  int amount = 0;
};

struct Profile
{
  std::optional<std::string> nickname;
  std::optional<int> level;
};

struct Owned
{
  std::string name;
  std::unique_ptr<int> payload;
};

struct View
{
  std::string_view text;
};

struct Nested
{
  std::optional<std::optional<int>> value;
};

struct Raw
{
  const char* text = nullptr;
};

template <typename T>
std::vector<nacar::FieldError> failedFields(const nacar::Result<T>& result)
{
  REQUIRE_FALSE(result.has_value());
  return result.error().fields;
}

template <typename Owner, typename Member, typename... Rules>
concept CanFieldWith = requires(Member Owner::* member, Rules... rules) {
  nacar::field(nacar::FieldSpec{.name = std::string_view{"name"},
                                .member = member},
               rules...);
};

template <typename T, typename... Fields>
concept ValidatesWith =
    requires(T value, Fields... fields) { nacar::validate(value, fields...); };
}

TEST_CASE("validate returns the value unchanged when every rule passes")
{
  const auto result = nacar::validate(
      Form{.name = "Ana", .email = "ana@example.org", .age = 30},
      nacar::field(nacar::FieldSpec{.name = "name", .member = &Form::name},
                   nacar::notEmpty()),
      nacar::field(nacar::FieldSpec{.name = "email", .member = &Form::email},
                   nacar::email()),
      nacar::field(nacar::FieldSpec{.name = "age", .member = &Form::age},
                   nacar::range(0, 120)));

  REQUIRE(result.has_value());
  CHECK(result->name == "Ana");
  CHECK(result->email == "ana@example.org");
  CHECK(result->age == 30);
}

TEST_CASE("validate moves the value into the result without copying it")
{
  auto owned = Owned{.name = "ok", .payload = std::make_unique<int>(7)};
  const auto* payload = owned.payload.get();

  auto result =
      nacar::validate(std::move(owned),
                      nacar::field(nacar::FieldSpec{.name = "name",
                                                    .member = &Owned::name},
                                   nacar::notEmpty()));

  REQUIRE(result.has_value());
  CHECK(result->payload.get() == payload);
  CHECK(*result->payload == 7);
}

TEST_CASE("validate with no fields returns the value")
{
  const auto result = nacar::validate(Form{.name = "x", .email = "", .age = 0});

  REQUIRE(result.has_value());
  CHECK(result->name == "x");
}

TEST_CASE("a field without rules never fails")
{
  const auto result =
      nacar::validate(Form{.name = "", .email = "", .age = 0},
                      nacar::field(nacar::FieldSpec{.name = "name",
                                                    .member = &Form::name}));

  CHECK(result.has_value());
}

TEST_CASE("validate reports each failing field in field order")
{
  const auto result =
      nacar::validate(Form{.name = "", .email = "not an address", .age = 200},
                      nacar::field(nacar::FieldSpec{.name = "name",
                                                    .member = &Form::name},
                                   nacar::notEmpty()),
                      nacar::field(nacar::FieldSpec{.name = "email",
                                                    .member = &Form::email},
                                   nacar::email()),
                      nacar::field(nacar::FieldSpec{.name = "age",
                                                    .member = &Form::age},
                                   nacar::range(0, 120)));

  REQUIRE_FALSE(result.has_value());
  CHECK(
      result.error() ==
      nacar::Error{.definition = &errors::INVALID_FIELDS,
                   .detail = {},
                   .fields = {nacar::FieldError{.field = "name",
                                                .rule = &errors::EMPTY},
                              nacar::FieldError{.field = "email",
                                                .rule = &errors::INVALID_EMAIL},
                              nacar::FieldError{.field = "age",
                                                .rule =
                                                    &errors::OUT_OF_RANGE}}});
}

TEST_CASE("validate checks later fields after an earlier field fails")
{
  const auto result =
      nacar::validate(Form{.name = "", .email = "ok@example.org", .age = -1},
                      nacar::field(nacar::FieldSpec{.name = "name",
                                                    .member = &Form::name},
                                   nacar::notEmpty()),
                      nacar::field(nacar::FieldSpec{.name = "email",
                                                    .member = &Form::email},
                                   nacar::email()),
                      nacar::field(nacar::FieldSpec{.name = "age",
                                                    .member = &Form::age},
                                   nacar::range(0, 120)));

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().fields ==
        std::vector<nacar::FieldError>{
            nacar::FieldError{.field = "name", .rule = &errors::EMPTY},
            nacar::FieldError{.field = "age", .rule = &errors::OUT_OF_RANGE}});
}

TEST_CASE("validate returns the INVALID_FIELDS definition with an empty detail")
{
  const auto result =
      nacar::validate(Form{.name = "", .email = "", .age = 0},
                      nacar::field(nacar::FieldSpec{.name = "name",
                                                    .member = &Form::name},
                                   nacar::notEmpty()));

  REQUIRE_FALSE(result.has_value());
  CHECK(nacar::is(result.error(), errors::INVALID_FIELDS));
  CHECK(result.error().detail.empty());
}

TEST_CASE("validate reports one error for each failing rule of a field")
{
  const auto check = [](const std::string& name) {
    return nacar::validate(Form{.name = name, .email = "", .age = 0},
                           nacar::field(nacar::FieldSpec{.name = "name",
                                                         .member = &Form::name},
                                        nacar::notEmpty(), nacar::notBlank(),
                                        nacar::maxLength(3)));
  };

  CHECK(check("abc").has_value());
  CHECK(
      failedFields(check("")) ==
      std::vector<nacar::FieldError>{nacar::FieldError{.field = "name",
                                                       .rule = &errors::EMPTY},
                                     nacar::FieldError{.field = "name",
                                                       .rule =
                                                           &errors::BLANK}});
  CHECK(failedFields(check("   ")) ==
        std::vector<nacar::FieldError>{
            nacar::FieldError{.field = "name", .rule = &errors::BLANK}});
  CHECK(failedFields(check("abcd")) ==
        std::vector<nacar::FieldError>{
            nacar::FieldError{.field = "name", .rule = &errors::TOO_LONG}});
  CHECK(
      failedFields(check("    ")) ==
      std::vector<nacar::FieldError>{nacar::FieldError{.field = "name",
                                                       .rule = &errors::BLANK},
                                     nacar::FieldError{.field = "name",
                                                       .rule =
                                                           &errors::TOO_LONG}});
}

TEST_CASE("validate checks a string_view member like a string")
{
  const auto empty =
      nacar::validate(View{.text = {}},
                      nacar::field(nacar::FieldSpec{.name = "text",
                                                    .member = &View::text},
                                   nacar::notEmpty()));
  const auto filled =
      nacar::validate(View{.text = "x"},
                      nacar::field(nacar::FieldSpec{.name = "text",
                                                    .member = &View::text},
                                   nacar::notEmpty()));

  CHECK(failedFields(empty) ==
        std::vector<nacar::FieldError>{
            nacar::FieldError{.field = "text", .rule = &errors::EMPTY}});
  CHECK(filled.has_value());
}

TEST_CASE("an absent optional member passes every rule")
{
  const auto result =
      nacar::validate(Profile{},
                      nacar::field(nacar::FieldSpec{.name = "nickname",
                                                    .member =
                                                        &Profile::nickname},
                                   nacar::notEmpty(), nacar::maxLength(3)),
                      nacar::field(nacar::FieldSpec{.name = "level",
                                                    .member = &Profile::level},
                                   nacar::range(1, 10)));

  CHECK(result.has_value());
}

TEST_CASE("a present optional member is checked by every rule")
{
  const auto result =
      nacar::validate(Profile{.nickname = std::string{}, .level = 11},
                      nacar::field(nacar::FieldSpec{.name = "nickname",
                                                    .member =
                                                        &Profile::nickname},
                                   nacar::notEmpty(), nacar::maxLength(3)),
                      nacar::field(nacar::FieldSpec{.name = "level",
                                                    .member = &Profile::level},
                                   nacar::range(1, 10)));

  REQUIRE_FALSE(result.has_value());
  CHECK(
      result.error().fields ==
      std::vector<nacar::FieldError>{
          nacar::FieldError{.field = "nickname", .rule = &errors::EMPTY},
          nacar::FieldError{.field = "level", .rule = &errors::OUT_OF_RANGE}});
}

TEST_CASE("a present optional member fails only when its value is invalid")
{
  const auto longNickname =
      nacar::validate(Profile{.nickname = std::string{"abcd"}, .level = 5},
                      nacar::field(nacar::FieldSpec{.name = "nickname",
                                                    .member =
                                                        &Profile::nickname},
                                   nacar::maxLength(3)),
                      nacar::field(nacar::FieldSpec{.name = "level",
                                                    .member = &Profile::level},
                                   nacar::range(1, 10)));
  const auto valid =
      nacar::validate(Profile{.nickname = std::string{"abc"}, .level = 1},
                      nacar::field(nacar::FieldSpec{.name = "nickname",
                                                    .member =
                                                        &Profile::nickname},
                                   nacar::maxLength(3)),
                      nacar::field(nacar::FieldSpec{.name = "level",
                                                    .member = &Profile::level},
                                   nacar::range(1, 10)));

  CHECK(failedFields(longNickname) ==
        std::vector<nacar::FieldError>{
            nacar::FieldError{.field = "nickname", .rule = &errors::TOO_LONG}});
  CHECK(valid.has_value());
}

TEST_CASE("the field name is copied into the error")
{
  const auto result = [] {
    const auto name = std::string{"lines[2].amount"};
    return nacar::validate(Line{.amount = 0},
                           nacar::field(nacar::FieldSpec{.name = name,
                                                         .member =
                                                             &Line::amount},
                                        nacar::range(1, 10)));
  }();

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().fields ==
        std::vector<nacar::FieldError>{
            nacar::FieldError{.field = "lines[2].amount",
                              .rule = &errors::OUT_OF_RANGE}});
}

TEST_CASE("a field accepts only the rules that its member type supports")
{
  STATIC_REQUIRE(CanFieldWith<Form, std::string, nacar::MaxLengthRule>);
  STATIC_REQUIRE(
      CanFieldWith<Form, std::string, nacar::NotEmptyRule, nacar::EmailRule>);
  STATIC_REQUIRE(!CanFieldWith<Form, std::string, nacar::MaxLengthRule,
                               nacar::RangeRule<int>>);
  STATIC_REQUIRE(!CanFieldWith<Form, int, nacar::MaxLengthRule>);
  STATIC_REQUIRE(CanFieldWith<Form, int, nacar::RangeRule<int>>);
  STATIC_REQUIRE(!CanFieldWith<Form, int, nacar::RangeRule<long>>);
  STATIC_REQUIRE(!CanFieldWith<Form, double, nacar::RangeRule<int>>);
  STATIC_REQUIRE(!CanFieldWith<Form, bool, nacar::NotEmptyRule>);
}

TEST_CASE("a field rejects an optional of an optional and a raw pointer")
{
  STATIC_REQUIRE(!CanFieldWith<Nested, std::optional<std::optional<int>>,
                               nacar::RangeRule<int>>);
  STATIC_REQUIRE(!CanFieldWith<Raw, const char*, nacar::NotEmptyRule>);
  STATIC_REQUIRE(
      CanFieldWith<Profile, std::optional<int>, nacar::RangeRule<int>>);
}

TEST_CASE("validate accepts only fields declared for its value type")
{
  STATIC_REQUIRE(
      ValidatesWith<
          Form, decltype(nacar::field(nacar::FieldSpec{.name = "name",
                                                       .member = &Form::name},
                                      nacar::notEmpty()))>);
  STATIC_REQUIRE(
      !ValidatesWith<
          Line, decltype(nacar::field(nacar::FieldSpec{.name = "name",
                                                       .member = &Form::name},
                                      nacar::notEmpty()))>);
}
