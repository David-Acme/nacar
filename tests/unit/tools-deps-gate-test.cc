#include "gates/deps-gate.hxx"
#include "gates/violation.hxx"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using nacar::gates::checkDependencies;
using nacar::gates::DependencyFile;
using nacar::gates::Violation;

std::vector<DependencyFile> layeredTree()
{
  return {
      {.path = "src/base/error/CMakeLists.txt",
       .text =
           "nacar_module(NAME base-error INTERFACE DEPENDS tl::expected)\n"},
      {.path = "src/base/text/CMakeLists.txt",
       .text = "nacar_module(NAME base-text SOURCES utf8.cc DEPENDS "
               "nacar::base-error)\n"},
      {.path = "src/base/text/utf8.cc",
       .text = "#include <nacar/base/text/utf8.hxx>\n"
               "#include <nacar/base/error/result.hxx>\n"},
      {.path = "src/base/json/CMakeLists.txt",
       .text = "nacar_module(NAME base-json SOURCES parse.cc DEPENDS "
               "nacar::base-error nacar::base-text)\n"},
      {.path = "src/base/json/parse.cc",
       .text = "#include <nacar/base/json/json.hxx>\n"
               "#include <nacar/base/text/utf8.hxx>\n"},
      {.path = "src/layout/CMakeLists.txt",
       .text = "nacar_module(NAME layout SOURCES layout.cc DEPENDS "
               "nacar::base-error)\n"},
      {.path = "src/layout/layout.cc",
       .text = "#include <nacar/base/error/result.hxx>\n"},
      {.path = "src/scene/CMakeLists.txt",
       .text = "nacar_module(NAME scene SOURCES scene.cc DEPENDS nacar::layout "
               "nacar::base-json)\n"},
      {.path = "src/scene/scene.cc",
       .text = "#include <nacar/layout/layout.hxx>\n"},
      {.path = "src/capi/CMakeLists.txt",
       .text = "add_library(nacar_capi SHARED app.cc)\n"
               "add_library(nacar::capi ALIAS nacar_capi)\n"
               "target_link_libraries(nacar_capi PUBLIC nacar::scene)\n"},
      {.path = "src/capi/app.cc",
       .text = "#include <nacar/nacar.h>\n"
               "#include <nacar/scene/scene.hxx>\n"},
  };
}

struct ReplaceFileSpec
{
  std::vector<DependencyFile>& files;
  std::string_view path;
  std::string text;
};

void replaceFile(ReplaceFileSpec spec)
{
  for (auto& file : spec.files) {
    if (file.path == spec.path) {
      file.text = std::move(spec.text);
      return;
    }
  }
  spec.files.push_back(DependencyFile{.path = std::string{spec.path},
                                      .text = std::move(spec.text)});
}

bool reports(const std::vector<Violation>& violations, std::string_view message)
{
  return std::ranges::any_of(violations, [message](const Violation& violation) {
    return violation.message == message;
  });
}
}

TEST_CASE("a tree that follows the layers has no violations")
{
  CHECK(checkDependencies(layeredTree()).empty());
}

TEST_CASE("a base module that depends on a higher layer is reported at its "
          "CMake line")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/json/CMakeLists.txt",
      .text = "nacar_module(NAME base-json SOURCES parse.cc DEPENDS "
              "nacar::base-error nacar::base-text nacar::layout)\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "src/base/json/CMakeLists.txt",
                  .line = 1,
                  .message =
                      "layer base must not depend on layer layout, which "
                      "is above it"});
}

TEST_CASE("an include of a higher layer is reported at the include line")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/json/CMakeLists.txt",
      .text = "nacar_module(NAME base-json SOURCES parse.cc DEPENDS "
              "nacar::base-error nacar::base-text nacar::layout)\n"});
  replaceFile(ReplaceFileSpec{.files = files,
                              .path = "src/base/json/parse.cc",
                              .text = "#include <nacar/base/json/json.hxx>\n"
                                      "#include <nacar/base/text/utf8.hxx>\n"
                                      "#include <nacar/layout/layout.hxx>\n"});

  const auto violations = checkDependencies(files);

  CHECK(violations.size() == 2);
  CHECK(violations.back() ==
        Violation{.path = "src/base/json/parse.cc",
                  .line = 3,
                  .message =
                      "layer base must not depend on layer layout, which "
                      "is above it"});
}

TEST_CASE(
    "a dependency on a layer at the same level declared after it is reported")
{
  auto files = layeredTree();
  replaceFile(
      ReplaceFileSpec{.files = files,
                      .path = "src/layout/CMakeLists.txt",
                      .text =
                          "nacar_module(NAME layout SOURCES layout.cc DEPENDS "
                          "nacar::base-error nacar::scene)\n"});

  const auto violations = checkDependencies(files);

  CHECK(reports(violations,
                "layer layout must not depend on layer scene, which is "
                "at its level and declared after it"));
  CHECK(reports(violations, "dependency cycle: scene -> layout -> scene"));
}

TEST_CASE(
    "a cycle between base modules is reported once at the edge that closes it")
{
  auto files = layeredTree();
  replaceFile(
      ReplaceFileSpec{.files = files,
                      .path = "src/base/text/CMakeLists.txt",
                      .text =
                          "nacar_module(NAME base-text SOURCES utf8.cc DEPENDS "
                          "nacar::base-error nacar::base-json)\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "src/base/text/CMakeLists.txt",
                  .line = 1,
                  .message = "dependency cycle: base/json -> base/text -> "
                             "base/json"});
}

TEST_CASE(
    "an include that CMake does not declare is reported at the include line")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/json/CMakeLists.txt",
      .text = "nacar_module(NAME base-json SOURCES parse.cc DEPENDS "
              "nacar::base-error)\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "src/base/json/parse.cc",
                  .line = 2,
                  .message =
                      "undeclared dependency on base/text, which base/json "
                      "does not list in DEPENDS"});
}

TEST_CASE(
    "a target_link_libraries line declares the dependencies of its folder")
{
  auto files = layeredTree();
  replaceFile(
      ReplaceFileSpec{.files = files,
                      .path = "src/capi/CMakeLists.txt",
                      .text = "add_library(nacar_capi SHARED app.cc)\n"
                              "add_library(nacar::capi ALIAS nacar_capi)\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "src/capi/app.cc",
                  .line = 2,
                  .message =
                      "undeclared dependency on scene, which capi does not "
                      "list in DEPENDS"});
}

TEST_CASE("a folder with no row in the layer table is reported")
{
  auto files = layeredTree();
  files.push_back({.path = "src/mystery/a.cc", .text = "int a;\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "src/mystery/a.cc",
                  .line = 0,
                  .message = "layer table has no row for folder 'mystery'"});
}

TEST_CASE("a new base module must be listed in the layer table on purpose")
{
  auto files = layeredTree();
  files.push_back({.path = "src/base/newmod/a.cc", .text = "int a;\n"});

  CHECK(reports(checkDependencies(files),
                "layer table has no row for folder 'base/newmod'"));
}

TEST_CASE("a C++ file directly under src is outside every layer")
{
  auto files = layeredTree();
  files.push_back({.path = "src/a.cc", .text = "int a;\n"});

  CHECK(reports(checkDependencies(files),
                "layer table has no row for folder ''"));
}

TEST_CASE("a CMake file with only add_subdirectory needs no layer row")
{
  auto files = layeredTree();
  files.push_back(
      {.path = "src/CMakeLists.txt", .text = "add_subdirectory(base)\n"});

  CHECK(checkDependencies(files).empty());
}

TEST_CASE("a nested folder inherits the layer of its parent")
{
  auto files = layeredTree();
  files.push_back({.path = "src/scene/nodes/node.cc", .text = "int a;\n"});

  CHECK(checkDependencies(files).empty());
}

TEST_CASE("a DEPENDS target that no CMake file under src declares is reported")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/json/CMakeLists.txt",
      .text = "nacar_module(NAME base-json SOURCES parse.cc DEPENDS "
              "nacar::base-error nacar::base-text nacar::nowhere)\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "src/base/json/CMakeLists.txt",
                  .line = 1,
                  .message = "nacar::nowhere is not declared under src/"});
}

TEST_CASE("a DEPENDS variable that the CMake file never sets is reported")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/json/CMakeLists.txt",
      .text = "nacar_module(NAME base-json SOURCES parse.cc DEPENDS "
              "${MISSING_DEPS})\n"});

  CHECK(reports(
      checkDependencies(files),
      "cannot resolve ${MISSING_DEPS}: this CMake file does not set it"));
}

TEST_CASE("a DEPENDS variable set in the same CMake file is expanded")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/json/CMakeLists.txt",
      .text = "set(JSON_DEPS nacar::base-error)\n"
              "list(APPEND JSON_DEPS nacar::base-text)\n"
              "nacar_module(NAME base-json SOURCES parse.cc DEPENDS "
              "${JSON_DEPS})\n"});

  CHECK(checkDependencies(files).empty());
}

TEST_CASE("a quoted include of a third-party header is not an edge")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{.files = files,
                              .path = "src/base/json/parse.cc",
                              .text = "#include <nacar/base/json/json.hxx>\n"
                                      "#include <nacar/base/text/utf8.hxx>\n"
                                      "#include \"tl/expected.hpp\"\n"
                                      "#include <fmt/format.h>\n"});

  CHECK(checkDependencies(files).empty());
}

TEST_CASE("a header in a subfolder of a module belongs to that module")
{
  auto files = layeredTree();
  files.push_back({.path = "src/base/time/CMakeLists.txt",
                   .text =
                       "nacar_module(NAME base-time SOURCES time.cc DEPENDS "
                       "nacar::base-error)\n"});
  files.push_back({.path = "src/base/time/time.cc",
                   .text = "#include \"base/time/tzdata/windows-zones.hxx\"\n"
                           "#include <nacar/base/error/result.hxx>\n"});
  files.push_back({.path = "src/base/time/tzdata/windows-zones.hxx",
                   .text = "#pragma once\n"});

  CHECK(checkDependencies(files).empty());
}

TEST_CASE("a test double is outside the layering")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{.files = files,
                              .path = "src/base/json/parse.cc",
                              .text =
                                  "#include <nacar/base/json/json.hxx>\n"
                                  "#include <nacar/base/text/utf8.hxx>\n"
                                  "#include <nacar/test/fixed-zone.hxx>\n"});
  files.push_back({.path = "include/nacar/test/fixed-zone.hxx",
                   .text = "#pragma once\n"
                           "#include <nacar/mystery/anything.hxx>\n"});

  CHECK(checkDependencies(files).empty());
}

TEST_CASE("a public header under include/nacar belongs to its folder")
{
  auto files = layeredTree();
  files.push_back({.path = "include/nacar/base/text/utf8.hxx",
                   .text = "#pragma once\n"
                           "#include <nacar/base/error/result.hxx>\n"
                           "#include <nacar/base/time/instant.hxx>\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "include/nacar/base/text/utf8.hxx",
                  .line = 3,
                  .message =
                      "undeclared dependency on base/time, which base/text "
                      "does not list in DEPENDS"});
}

TEST_CASE("a root public header belongs to the capi layer")
{
  auto files = layeredTree();
  files.push_back({.path = "include/nacar/nacar.hxx",
                   .text = "#pragma once\n"
                           "#include <nacar/base/error/result.hxx>\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "include/nacar/nacar.hxx",
                  .line = 2,
                  .message =
                      "undeclared dependency on base/error, which capi does "
                      "not list in DEPENDS"});
}

TEST_CASE("an include inside a block comment is not an edge")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{.files = files,
                              .path = "src/base/json/parse.cc",
                              .text =
                                  "/*\n#include <nacar/layout/layout.hxx>\n*/\n"
                                  "#include <nacar/base/text/utf8.hxx>\n"});

  CHECK(checkDependencies(files).empty());
}

TEST_CASE("a file the scanner cannot read is reported")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{.files = files,
                              .path = "src/base/json/parse.cc",
                              .text = "/* open\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().path == "src/base/json/parse.cc");
  CHECK(violations.front().message == "Unterminated block comment");
}

TEST_CASE("a generator expression nested in DEPENDS names a higher layer")
{
  auto files = layeredTree();
  replaceFile(
      ReplaceFileSpec{.files = files,
                      .path = "src/base/text/CMakeLists.txt",
                      .text =
                          "nacar_module(NAME base-text SOURCES utf8.cc DEPENDS "
                          "nacar::base-error $<$<PLATFORM_ID:Linux>:"
                          "$<$<CONFIG:Debug>:nacar::layout>>)\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "src/base/text/CMakeLists.txt",
                  .line = 1,
                  .message = "layer base must not depend on layer layout, "
                             "which is above it"});
}

TEST_CASE("a TARGET_NAME generator expression in a link list names a higher "
          "layer")
{
  const auto violations = checkDependencies(
      {{.path = "src/scene/CMakeLists.txt",
        .text = "nacar_module(NAME scene SOURCES scene.cc)\n"},
       {.path = "src/base/text/CMakeLists.txt",
        .text = "target_link_libraries(nacar_base_text PRIVATE "
                "$<TARGET_NAME:nacar::scene>)\n"}});

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "src/base/text/CMakeLists.txt",
                  .line = 1,
                  .message = "layer base must not depend on layer scene, "
                             "which is above it"});
}

TEST_CASE("the targets inside a generator expression are checked one by one")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/text/CMakeLists.txt",
      .text = "nacar_module(NAME base-text SOURCES utf8.cc DEPENDS "
              "nacar::base-error \"$<$<BOOL:1>:nacar::base-error;"
              "nacar::layout>\")\n"
              "target_link_libraries(nacar_base_text PRIVATE "
              "$<IF:$<BOOL:1>,nacar::base-error,nacar::layout>)\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 2);
  CHECK(violations[0] ==
        Violation{.path = "src/base/text/CMakeLists.txt",
                  .line = 1,
                  .message = "layer base must not depend on layer layout, "
                             "which is above it"});
  CHECK(violations[1] ==
        Violation{.path = "src/base/text/CMakeLists.txt",
                  .line = 2,
                  .message = "layer base must not depend on layer layout, "
                             "which is above it"});
}

TEST_CASE("an unbalanced generator expression is reported at its line")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/text/CMakeLists.txt",
      .text = "nacar_module(NAME base-text SOURCES utf8.cc DEPENDS "
              "nacar::base-error)\n"
              "target_link_libraries(nacar_base_text PRIVATE "
              "$<$<BOOL:1>:nacar::base-error)\n"
              "target_link_libraries(nacar_base_text PRIVATE $<BOOL:1>>)\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 2);
  CHECK(violations[0] ==
        Violation{.path = "src/base/text/CMakeLists.txt",
                  .line = 2,
                  .message = "cannot parse generator expression "
                             "'$<$<BOOL:1>:nacar::base-error': '$<' and '>' do "
                             "not pair up"});
  CHECK(violations[1] ==
        Violation{.path = "src/base/text/CMakeLists.txt",
                  .line = 3,
                  .message = "cannot parse generator expression "
                             "'$<BOOL:1>>': '$<' and '>' do not pair up"});
}

TEST_CASE("a DEPENDS variable inside a generator expression is expanded")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/json/CMakeLists.txt",
      .text = "set(JSON_UPWARD nacar::layout)\n"
              "nacar_module(NAME base-json SOURCES parse.cc DEPENDS "
              "nacar::base-error nacar::base-text "
              "$<$<BOOL:1>:${JSON_UPWARD}>)\n"});

  const auto violations = checkDependencies(files);

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        Violation{.path = "src/base/json/CMakeLists.txt",
                  .line = 2,
                  .message = "layer base must not depend on layer layout, "
                             "which is above it"});
}

TEST_CASE("generator expressions that name lower layers are allowed")
{
  auto files = layeredTree();
  replaceFile(ReplaceFileSpec{
      .files = files,
      .path = "src/base/json/CMakeLists.txt",
      .text = "nacar_module(NAME base-json SOURCES parse.cc DEPENDS "
              "$<$<PLATFORM_ID:Android>:$<TARGET_NAME:nacar::base-error>> "
              "$<LINK_ONLY:nacar::base-text>)\n"});

  CHECK(checkDependencies(files).empty());
}
