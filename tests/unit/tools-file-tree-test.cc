#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <gates/file-tree.hxx>
#include <nacar/base/error/result.hxx>
#include <gates/gate-errors.hxx>
#include <string>
#include <vector>

namespace
{
namespace fs = std::filesystem;

fs::path scratchRoot(const std::string& name)
{
  auto root = fs::temp_directory_path() / ("nacar-gates-" + name);
  fs::remove_all(root);
  fs::create_directories(root);
  return root;
}

void writeFile(const fs::path& file, const std::string& content)
{
  fs::create_directories(file.parent_path());
  auto stream = std::ofstream{file, std::ios::binary};
  stream << content;
}
}

TEST_CASE("listing a missing directory fails with an unreadable directory error")
{
  const auto result = nacar::gates::listFiles(fs::temp_directory_path() / "nacar-gates-missing-dir-xyz");

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNREADABLE_DIRECTORY));
}

TEST_CASE("listing a regular file fails with an unreadable directory error")
{
  const auto root = scratchRoot("tree-file");
  writeFile(root / "a.cc", "int a;\n");

  const auto result = nacar::gates::listFiles(root / "a.cc");

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNREADABLE_DIRECTORY));
  fs::remove_all(root);
}

TEST_CASE("listing returns sorted relative paths of regular files")
{
  const auto root = scratchRoot("tree-sorted");
  writeFile(root / "src" / "b.cc", "int b;\n");
  writeFile(root / "src" / "a.cc", "int a;\n");
  writeFile(root / "README.md", "# a\n");

  const auto files = nacar::gates::listFiles(root).value();

  CHECK(files == std::vector<std::string>{"README.md", "src/a.cc", "src/b.cc"});
  fs::remove_all(root);
}

TEST_CASE("listing skips the git build and tests gates folders")
{
  const auto root = scratchRoot("tree-skip");
  writeFile(root / ".git" / "HEAD", "ref\n");
  writeFile(root / "build" / "x.cc", "int x;\n");
  writeFile(root / "tests" / "gates" / "fail.cc", "int f;\n");
  writeFile(root / "tests" / "unit" / "a-test.cc", "int a;\n");

  const auto files = nacar::gates::listFiles(root).value();

  CHECK(files == std::vector<std::string>{"tests/unit/a-test.cc"});
  fs::remove_all(root);
}

TEST_CASE("a build folder in a subdirectory is still listed")
{
  const auto root = scratchRoot("tree-nested-build");
  writeFile(root / "src" / "build" / "x.cc", "int x;\n");

  CHECK(nacar::gates::listFiles(root).value() == std::vector<std::string>{"src/build/x.cc"});
  fs::remove_all(root);
}

TEST_CASE("reading a file returns its bytes")
{
  const auto root = scratchRoot("tree-read");
  writeFile(root / "a.cc", "int a;\nint b;\n");

  CHECK(nacar::gates::readFile(root / "a.cc").value() == "int a;\nint b;\n");
  fs::remove_all(root);
}

TEST_CASE("reading a missing file fails with an unreadable file error")
{
  const auto result = nacar::gates::readFile(fs::temp_directory_path() / "nacar-gates-missing-file-xyz.cc");

  REQUIRE(!result.has_value());
  CHECK(nacar::is(result.error(), nacar::gate_errors::UNREADABLE_FILE));
}
