#include "gates/gate-errors.hxx"
#include "gates/tree-gate.hxx"
#include "gates/violation.hxx"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <ios>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace
{
namespace fs = std::filesystem;

fs::path scratchRoot(const std::string& name)
{
  auto root =
      fs::temp_directory_path() / ("nacar-gates-tree-" + name + "-" +
                                   std::to_string(std::random_device{}()));
  fs::remove_all(root);
  fs::create_directories(root);
  return root;
}

bool readable(const fs::path& path)
{
  if (fs::is_directory(path)) {
    auto error = std::error_code{};
    static_cast<void>(fs::directory_iterator{path, error});
    return !error;
  }
  return std::ifstream{path}.is_open();
}

void writeFile(const fs::path& file, const std::string& content)
{
  fs::create_directories(file.parent_path());
  auto stream = std::ofstream{file, std::ios::binary};
  stream << content;
}
}

TEST_CASE("only the known gate names are accepted")
{
  CHECK(nacar::gates::isKnownGate("comments"));
  CHECK(nacar::gates::isKnownGate("banned"));
  CHECK(nacar::gates::isKnownGate("layout"));
  CHECK(nacar::gates::isKnownGate("log-content"));
  CHECK(nacar::gates::isKnownGate("licenses"));
  CHECK(nacar::gates::isKnownGate("abi"));
  CHECK(nacar::gates::isKnownGate("deps"));
  CHECK(nacar::gates::isKnownGate("includes"));
  CHECK(!nacar::gates::isKnownGate("Banned"));
  CHECK(!nacar::gates::isKnownGate("log_content"));
  CHECK(!nacar::gates::isKnownGate(""));
}

TEST_CASE("the unknown gate message names every gate the tree accepts")
{
  const auto message =
      std::string_view{nacar::gate_errors::UNKNOWN_GATE.message};

  for (const auto gate : {"comments", "banned", "layout", "log-content",
                          "licenses", "abi", "deps", "includes"}) {
    CAPTURE(gate);
    CHECK(nacar::gates::isKnownGate(gate));
    CHECK(message.find(gate) != std::string_view::npos);
  }
}

TEST_CASE("an unknown gate name fails before the tree is read")
{
  const auto result =
      nacar::gates::checkTree("format", fs::temp_directory_path());

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNKNOWN_GATE));
  CHECK(result.error().detail == "format");
}

TEST_CASE("a missing root fails with an unreadable directory error")
{
  const auto result =
      nacar::gates::checkTree("banned",
                              fs::temp_directory_path() /
                                  "nacar-gates-tree-missing-root-xyz");

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNREADABLE_DIRECTORY));
}

TEST_CASE("a clean tree has no violations for any gate")
{
  const auto root = scratchRoot("clean");
  writeFile(root / "src" / "a.cc", "int a = 1;\n");

  CHECK(nacar::gates::checkTree("banned", root).value().empty());
  CHECK(nacar::gates::checkTree("comments", root).value().empty());
  CHECK(nacar::gates::checkTree("layout", root).value().empty());
  fs::remove_all(root);
}

TEST_CASE("the banned gate reports its violations with the relative path")
{
  const auto root = scratchRoot("banned");
  writeFile(root / "src" / "a.cc", "int a;\nthrow a;\n");

  const auto violations = nacar::gates::checkTree("banned", root).value();

  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{.path = "src/a.cc",
                                .line = 2,
                                .message = "throw is not allowed"});
  fs::remove_all(root);
}

TEST_CASE("the comments gate reports comments in C++ and CMake files")
{
  const auto root = scratchRoot("comments");
  writeFile(root / "src" / "a.cc", "// note\n");
  writeFile(root / "CMakeLists.txt", "set(A 1) # note\n");

  CHECK(nacar::gates::checkTree("comments", root).value().size() == 2);
  fs::remove_all(root);
}

TEST_CASE("the layout gate reports a bad file name")
{
  const auto root = scratchRoot("layout");
  writeFile(root / "src" / "Bad.cc", "int a;\n");

  const auto violations = nacar::gates::checkTree("layout", root).value();

  REQUIRE(violations.size() == 1);
  CHECK(violations.front().message == "file name must be kebab-case");
  fs::remove_all(root);
}

TEST_CASE(
    "a file that cannot be read is reported and the other files are checked")
{
  const auto root = scratchRoot("unreadable");
  writeFile(root / "src" / "a.cc", "throw a;\n");
  writeFile(root / "src" / "b.cc", "int b;\n");
  fs::permissions(root / "src" / "a.cc", fs::perms::none);
  const auto enforced = !readable(root / "src" / "a.cc");

  const auto violations = nacar::gates::checkTree("banned", root).value();
  fs::permissions(root / "src" / "a.cc",
                  fs::perms::owner_read | fs::perms::owner_write);

  if (!enforced) {
    fs::remove_all(root);
    SKIP("this user reads a file without read permission");
  }
  REQUIRE(violations.size() == 1);
  CHECK(violations.front() ==
        nacar::gates::Violation{.path = "src/a.cc",
                                .line = 0,
                                .message = "file cannot be read"});
  fs::remove_all(root);
}
