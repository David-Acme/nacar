#include <array>
#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nacar/abi-errors.hxx>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/nacar.h>
#include <nacar/nacar.hxx>
#include <string>
#include <string_view>
#include <utility>

namespace
{
constexpr std::string_view VALID_ID = "dev.nacar.hello";
constexpr std::uint32_t EXPECTED_MAJOR = NACAR_VERSION_MAJOR;
constexpr std::uint32_t EXPECTED_MINOR = NACAR_VERSION_MINOR;
constexpr std::uint32_t EXPECTED_PATCH = NACAR_VERSION_PATCH;

std::uint32_t fullSize()
{
  return static_cast<std::uint32_t>(sizeof(nacar_app_desc));
}

nacar_app_desc descriptor(std::string_view id, std::uint32_t structSize)
{
  return nacar_app_desc{.struct_size = structSize,
                        .id = nacar_str{.data = id.data(), .size = id.size()}};
}

std::string_view textOf(nacar_str text)
{
  return std::string_view{text.data, text.size};
}

nacar::App takeApp(nacar::App& source)
{
  return std::move(source);
}

struct CodeCase
{
  nacar_result result;
  const nacar::ErrorDefinition* definition;
};
}

TEST_CASE("the wrapper creates an app and reads its id back")
{
  auto created = nacar::App::create({.id = VALID_ID});

  REQUIRE(created.has_value());
  CHECK(created->id() == VALID_ID);
}

TEST_CASE(
    "the raw version function reports the version the library was built with")
{
  const auto raw = nacar_version_get();

  CHECK(raw.major == EXPECTED_MAJOR);
  CHECK(raw.minor == EXPECTED_MINOR);
  CHECK(raw.patch == EXPECTED_PATCH);
}

TEST_CASE("the wrapper version matches the raw version function")
{
  const auto raw = nacar_version_get();

  CHECK(nacar::version() == nacar::Version{.major = raw.major,
                                           .minor = raw.minor,
                                           .patch = raw.patch});
}

TEST_CASE("versions that differ only in patch are not equal")
{
  const auto current = nacar::version();
  auto other = current;
  ++other.patch;
  CHECK(!(other == current));
}

TEST_CASE("valid ids with the grammar's edge shapes are accepted")
{
  const auto valid =
      std::array<std::string_view, 7>{"a.b",       "d1.x2-3", "dev.x-y",
                                      "dev.x.y.z", "dev.a-",  "dev.nacar.hello",
                                      "z0.a09"};

  for (const auto id : valid) {
    INFO(std::string{id});
    auto created = nacar::App::create({.id = id});
    REQUIRE(created.has_value());
    CHECK(created->id() == id);
  }
}

TEST_CASE("malformed ids are rejected with abi.invalid-app-id")
{
  const auto invalid =
      std::array<std::string_view, 22>{"",
                                       "Dev.x",
                                       "deV.x",
                                       "dev.aB",
                                       "dev.x~",
                                       "dev{x.y",
                                       "dev-x.y",
                                       "dev",
                                       "dev..x",
                                       "dev.x ",
                                       " dev.x",
                                       "dev.",
                                       ".dev",
                                       "dev.-x",
                                       "1dev.x",
                                       "dev.X",
                                       "dev.x.",
                                       "dev/x",
                                       "dev.x\n",
                                       std::string_view{"dev.x\0y", 7},
                                       "dev.\xC3\xA9",
                                       "dev.\xFF\xFE"};

  for (const auto id : invalid) {
    INFO(std::string{id});
    const auto result = nacar::App::create({.id = id});
    REQUIRE_FALSE(result.has_value());
    CHECK(nacar::is(result.error(), nacar::abi_errors::INVALID_APP_ID));
    CHECK(result.error().detail.empty());
    CHECK(result.error().fields.empty());
  }
}

TEST_CASE("an id with a null data pointer is an empty id or a null argument")
{
  nacar_app* app = nullptr;
  const auto empty =
      nacar_app_desc{.struct_size = fullSize(),
                     .id = nacar_str{.data = nullptr, .size = 0}};
  const auto nullData =
      nacar_app_desc{.struct_size = fullSize(),
                     .id = nacar_str{.data = nullptr, .size = 1}};

  const auto emptyResult = nacar_app_create(&empty, &app);
  CHECK(emptyResult.ok == 0);
  CHECK(textOf(emptyResult.error_code) == "abi.invalid-app-id");

  const auto nullResult = nacar_app_create(&nullData, &app);
  CHECK(nullResult.ok == 0);
  CHECK(textOf(nullResult.error_code) == "abi.null-argument");
  CHECK(app == nullptr);
}

TEST_CASE("a null descriptor is abi.null-argument")
{
  nacar_app* app = nullptr;

  const auto result = nacar_app_create(nullptr, &app);

  CHECK(result.ok == 0);
  CHECK(textOf(result.error_code) == "abi.null-argument");
  CHECK(app == nullptr);
}

TEST_CASE("a null output pointer is abi.null-argument")
{
  const auto desc = descriptor(VALID_ID, fullSize());

  const auto result = nacar_app_create(&desc, nullptr);

  CHECK(result.ok == 0);
  CHECK(textOf(result.error_code) == "abi.null-argument");
}

TEST_CASE("a null output pointer is reported before an invalid id")
{
  const auto desc = descriptor("", fullSize());

  const auto result = nacar_app_create(&desc, nullptr);

  CHECK(textOf(result.error_code) == "abi.null-argument");
}

TEST_CASE("a null descriptor is reported before an invalid output")
{
  nacar_app* app = nullptr;

  const auto result = nacar_app_create(nullptr, &app);

  CHECK(textOf(result.error_code) == "abi.null-argument");
  CHECK(app == nullptr);
}

TEST_CASE("a struct_size smaller than the descriptor is abi.struct-too-small")
{
  nacar_app* app = nullptr;
  const auto shortSize = descriptor(VALID_ID, fullSize() - 1);
  const auto zeroSize = descriptor(VALID_ID, 0);

  const auto shortResult = nacar_app_create(&shortSize, &app);
  CHECK(shortResult.ok == 0);
  CHECK(textOf(shortResult.error_code) == "abi.struct-too-small");
  CHECK(app == nullptr);

  const auto zeroResult = nacar_app_create(&zeroSize, &app);
  CHECK(zeroResult.ok == 0);
  CHECK(textOf(zeroResult.error_code) == "abi.struct-too-small");
  CHECK(app == nullptr);
}

TEST_CASE("the struct_size check runs before the id check")
{
  nacar_app* app = nullptr;
  const auto desc = descriptor("", 0);

  const auto result = nacar_app_create(&desc, &app);

  CHECK(textOf(result.error_code) == "abi.struct-too-small");
  CHECK(app == nullptr);
}

TEST_CASE("a struct_size at or above the descriptor size is accepted")
{
  const auto sizes =
      std::array<std::uint32_t, 3>{fullSize(), fullSize() + 8,
                                   std::numeric_limits<std::uint32_t>::max()};

  for (const auto size : sizes) {
    INFO("struct_size " << size);
    nacar_app* app = nullptr;
    const auto desc = descriptor(VALID_ID, size);
    const auto result = nacar_app_create(&desc, &app);
    REQUIRE(result.ok == 1);
    CHECK(textOf(nacar_app_id(app)) == VALID_ID);
    nacar_app_destroy(app);
  }
}

TEST_CASE("a failed create leaves the output handle null")
{
  nacar_app* live = nullptr;
  const auto good = descriptor(VALID_ID, fullSize());
  REQUIRE(nacar_app_create(&good, &live).ok == 1);
  REQUIRE(live != nullptr);

  const auto bad = descriptor("Dev.x", fullSize());
  nacar_app* out = live;
  const auto result = nacar_app_create(&bad, &out);

  CHECK(result.ok == 0);
  CHECK(out == nullptr);
  nacar_app_destroy(live);
}

TEST_CASE("a successful create returns a handle and an empty error result")
{
  nacar_app* app = nullptr;
  const auto desc = descriptor(VALID_ID, fullSize());

  const auto result = nacar_app_create(&desc, &app);

  REQUIRE(result.ok == 1);
  CHECK(app != nullptr);
  CHECK(result.error_code.data != nullptr);
  CHECK(result.error_code.size == 0);
  CHECK(result.error_message.data != nullptr);
  CHECK(result.error_message.size == 0);
  CHECK(textOf(nacar_app_id(app)) == VALID_ID);
  nacar_app_destroy(app);
}

TEST_CASE("a failed create reports the catalog code and message")
{
  nacar_app* app = nullptr;
  const auto good = descriptor(VALID_ID, fullSize());
  const auto nullOutput = nacar_app_create(&good, nullptr);
  CHECK(textOf(nullOutput.error_code) == nacar::abi_errors::NULL_ARGUMENT.code);
  CHECK(textOf(nullOutput.error_message) ==
        nacar::abi_errors::NULL_ARGUMENT.message);

  const auto undersized = descriptor(VALID_ID, 1);
  const auto tooSmall = nacar_app_create(&undersized, &app);
  CHECK(tooSmall.ok == 0);
  CHECK(textOf(tooSmall.error_code) ==
        nacar::abi_errors::STRUCT_TOO_SMALL.code);
  CHECK(textOf(tooSmall.error_message) ==
        nacar::abi_errors::STRUCT_TOO_SMALL.message);

  const auto bad = descriptor("dev", fullSize());
  const auto invalid = nacar_app_create(&bad, &app);
  CHECK(invalid.ok == 0);
  CHECK(textOf(invalid.error_code) == nacar::abi_errors::INVALID_APP_ID.code);
  CHECK(textOf(invalid.error_message) ==
        nacar::abi_errors::INVALID_APP_ID.message);
}

TEST_CASE("nacar_app_destroy accepts a null handle")
{
  nacar_app_destroy(nullptr);

  SUCCEED();
}

TEST_CASE(
    "nacar_app_id of a null handle is an empty string with a non-null pointer")
{
  const auto text = nacar_app_id(nullptr);

  CHECK(text.size == 0);
  CHECK(text.data != nullptr);
}

TEST_CASE("the id keeps its address when the app is moved")
{
  auto app = nacar::App::create({.id = VALID_ID}).value();
  const auto before = app.id().data();

  const auto moved = std::move(app);

  CHECK(moved.id().data() == before);
  CHECK(moved.id() == VALID_ID);
}

TEST_CASE("a moved-from App reports an empty id")
{
  auto source = nacar::App::create({.id = VALID_ID}).value();

  const auto destination = takeApp(source);

  CHECK(source.id().empty());
  CHECK(destination.id() == VALID_ID);
}

TEST_CASE("a moved-from App is destroyed once by its new owner")
{
  auto first = nacar::App::create({.id = VALID_ID}).value();

  const auto second = std::move(first);

  CHECK(second.id() == VALID_ID);
}

TEST_CASE("move assignment releases the previous app exactly once")
{
  auto target = nacar::App::create({.id = "dev.first"}).value();
  auto source = nacar::App::create({.id = VALID_ID}).value();

  target = std::move(source);

  CHECK(target.id() == VALID_ID);
}

TEST_CASE("move assignment of an app to itself keeps the app")
{
  auto app = nacar::App::create({.id = VALID_ID}).value();
  auto& alias = app;

  app = std::move(alias);

  CHECK(app.id() == VALID_ID);
}

TEST_CASE(
    "a wrapper error from the catalog carries the definition and no detail")
{
  const auto result = nacar::App::create({.id = ""});

  REQUIRE_FALSE(result.has_value());
  CHECK(result.error().definition == &nacar::abi_errors::INVALID_APP_ID);
  CHECK(result.error().detail.empty());
  CHECK(result.error().fields.empty());
}

TEST_CASE(
    "an unknown result code maps to UNKNOWN_ERROR and keeps its text as detail")
{
  const auto result =
      nacar_result{.ok = 0,
                   .error_code = nacar_str{.data = "abi.future", .size = 10},
                   .error_message = nacar_str{.data = "future", .size = 6}};

  const auto error = nacar::detail::toError(result);

  CHECK(nacar::is(error, nacar::abi_errors::UNKNOWN_ERROR));
  CHECK(error.definition->code == "abi.unknown-error");
  CHECK(error.definition->message ==
        "Unknown error reported by the nacar runtime");
  CHECK(error.detail == "abi.future: future");
}

TEST_CASE("each library code maps to its catalog definition without detail")
{
  const auto cases = std::array<CodeCase, 3>{
      CodeCase{.result = nacar_result{.ok = 0,
                                      .error_code =
                                          nacar_str{.data = "abi.null-argument",
                                                    .size = 17},
                                      .error_message =
                                          nacar_str{.data = "", .size = 0}},
               .definition = &nacar::abi_errors::NULL_ARGUMENT},
      CodeCase{.result =
                   nacar_result{.ok = 0,
                                .error_code =
                                    nacar_str{.data = "abi.struct-too-small",
                                              .size = 20},
                                .error_message =
                                    nacar_str{.data = "", .size = 0}},
               .definition = &nacar::abi_errors::STRUCT_TOO_SMALL},
      CodeCase{.result =
                   nacar_result{.ok = 0,
                                .error_code =
                                    nacar_str{.data = "abi.invalid-app-id",
                                              .size = 18},
                                .error_message =
                                    nacar_str{.data = "", .size = 0}},
               .definition = &nacar::abi_errors::INVALID_APP_ID}};

  for (const auto& mapping : cases) {
    const auto error = nacar::detail::toError(mapping.result);
    CHECK(error.definition == mapping.definition);
    CHECK(error.detail.empty());
  }
}

TEST_CASE("repeated create and destroy leave no handle behind")
{
  auto total = std::size_t{0};

  for (auto index = 0; index < 10000; ++index) {
    const auto app = nacar::App::create({.id = VALID_ID}).value();
    total += app.id().size();
  }

  CHECK(total == std::size_t{10000} * VALID_ID.size());
}
