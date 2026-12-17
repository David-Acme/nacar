#include "cli-invoke.hxx"
#include "cli/project-files.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/verifier.hxx"
#include "scratch-directory.hxx"

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <istream>
#include <iterator>
#include <string>
#include <string_view>
#if defined(NACAR_TEST_WINDOWS)
#include <system_error>
#endif
#include <vector>

namespace
{
using nacar::cli::MAX_SOURCE_FILE_BYTES;
using nacar::test_support::invoke;
using nacar::test_support::ScratchDirectory;
using nacar::test_support::toBytes;
using nacar::test_support::writeFile;

constexpr std::string_view VALID_SOURCE = "export component Holder {\n"
                                          "    in property enabled: bool\n"
                                          "    property total: length = 5dp\n"
                                          "}\n";
constexpr std::string_view CHECK_ERROR_SOURCE =
    "export component Bad {\n    property total: length = 5\n}\n";

std::string readStream(std::istream& stream)
{
  return std::string{std::istreambuf_iterator<char>{stream},
                     std::istreambuf_iterator<char>{}};
}

std::string readBytes(const std::filesystem::path& file)
{
  auto stream = std::ifstream{file, std::ios::binary};
  return readStream(stream);
}

std::vector<std::string> entriesOf(const std::filesystem::path& directory)
{
  auto names = std::vector<std::string>{};
  for (const auto& entry : std::filesystem::directory_iterator{directory}) {
    names.push_back(entry.path().filename().string());
  }
  return names;
}

void expectVerifiedBlob(const std::string& bytes)
{
  const auto blob = toBytes(bytes);
  const auto decoded = nacar::vm::decodeBlob(blob);
  REQUIRE(decoded.has_value());
  const auto verified = nacar::vm::verifyProgram(*decoded);
  CHECK(verified.has_value());
}
}

TEST_CASE("compile of a valid source writes a blob that decodes and verifies "
          "and prints nothing")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "App.nac", VALID_SOURCE);
  const auto output = scratch.path() / "App.blob";
  const auto result = invoke({"compile", (scratch.path() / "App.nac").string(),
                              "--out", output.string()});
  CHECK(result.code == 0);
  CHECK(result.out.empty());
  CHECK(result.err.empty());
  REQUIRE(std::filesystem::is_regular_file(output));
  expectVerifiedBlob(readBytes(output));
}

TEST_CASE("compile of the same source in two directories writes identical "
          "bytes")
{
  const auto first = ScratchDirectory{};
  const auto second = ScratchDirectory{};
  writeFile(first.path() / "App.nac", VALID_SOURCE);
  writeFile(second.path() / "Other" / "App.nac", VALID_SOURCE);
  const auto a = first.path() / "App.blob";
  const auto b = second.path() / "App.blob";
  CHECK(invoke({"compile", (first.path() / "App.nac").string(), "--out",
                a.string()})
            .code == 0);
  CHECK(invoke({"compile", (second.path() / "Other" / "App.nac").string(),
                "--out", b.string()})
            .code == 0);
  CHECK(readBytes(a) == readBytes(b));
  CHECK(readBytes(a).size() > 0);
}

TEST_CASE("compile replaces an existing destination with the new bytes")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "App.nac", VALID_SOURCE);
  const auto reference = scratch.path() / "reference.blob";
  REQUIRE(invoke({"compile", (scratch.path() / "App.nac").string(), "--out",
                  reference.string()})
              .code == 0);
  const auto output = scratch.path() / "App.blob";
  writeFile(output, "old contents that are not a blob");
  const auto result = invoke({"compile", (scratch.path() / "App.nac").string(),
                              "--out", output.string()});
  CHECK(result.code == 0);
  CHECK(readBytes(output) == readBytes(reference));
  CHECK(entriesOf(scratch.path()).size() == 3);
}

TEST_CASE("compile replaces the destination instead of writing through it, so "
          "the old file keeps its bytes")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "App.nac", VALID_SOURCE);
  const auto output = scratch.path() / "App.blob";
  writeFile(output, "old contents that are not a blob");
#if defined(NACAR_TEST_WINDOWS)
  const auto kept = scratch.path() / "kept.blob";
  auto error = std::error_code{};
  std::filesystem::create_hard_link(output, kept, error);
  REQUIRE_FALSE(error);
  const auto result = invoke({"compile", (scratch.path() / "App.nac").string(),
                              "--out", output.string()});
  CHECK(result.code == 0);
  CHECK(readBytes(kept) == "old contents that are not a blob");
#else
  auto kept = std::ifstream{output, std::ios::binary};
  REQUIRE(kept.is_open());
  const auto result = invoke({"compile", (scratch.path() / "App.nac").string(),
                              "--out", output.string()});
  CHECK(result.code == 0);
  CHECK(readStream(kept) == "old contents that are not a blob");
#endif
  expectVerifiedBlob(readBytes(output));
}

TEST_CASE("a source with diagnostics exits 1, prints them, writes no output "
          "and leaves the existing file byte-identical")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "Bad.nac", CHECK_ERROR_SOURCE);
  const auto output = scratch.path() / "Bad.blob";
  writeFile(output, "previous blob");
  const auto result = invoke({"compile", (scratch.path() / "Bad.nac").string(),
                              "--out", output.string()});
  CHECK(result.code == 1);
  CHECK(result.out.empty());
  CHECK(result.err ==
        (scratch.path() / "Bad.nac").string() +
            ":2:30: Number has no unit; only a bare 0 may omit it "
            "[check.missing-unit]\n");
  CHECK(readBytes(output) == "previous blob");
  CHECK(entriesOf(scratch.path()).size() == 2);
}

TEST_CASE("a source with diagnostics and no existing file writes nothing")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "Bad.nac", CHECK_ERROR_SOURCE);
  const auto output = scratch.path() / "Bad.blob";
  const auto result = invoke({"compile", (scratch.path() / "Bad.nac").string(),
                              "--out", output.string()});
  CHECK(result.code == 1);
  CHECK_FALSE(std::filesystem::exists(output));
  CHECK(entriesOf(scratch.path()).size() == 1);
}

TEST_CASE("a missing source exits 2 with cli.missing-file")
{
  const auto scratch = ScratchDirectory{};
  const auto result = invoke({"compile", (scratch.path() / "none.nac").string(),
                              "--out", (scratch.path() / "x.blob").string()});
  CHECK(result.code == 2);
  CHECK(result.out.empty());
  CHECK(result.err.find("cli.missing-file") != std::string::npos);
}

TEST_CASE("a directory given as the source exits 2 with cli.not-regular-file")
{
  const auto scratch = ScratchDirectory{};
  const auto result = invoke({"compile", scratch.path().string(), "--out",
                              (scratch.path() / "x.blob").string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.not-regular-file") != std::string::npos);
}

TEST_CASE("a destination in a missing directory exits 2 with "
          "cli.unwritable-output")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "App.nac", VALID_SOURCE);
  const auto result =
      invoke({"compile", (scratch.path() / "App.nac").string(), "--out",
              (scratch.path() / "missing" / "x.blob").string()});
  CHECK(result.code == 2);
  CHECK(result.out.empty());
  CHECK(result.err.find("cli.unwritable-output") != std::string::npos);
}

TEST_CASE(
    "a destination that is a directory exits 2 with cli.unwritable-output "
    "and leaves no temporary file")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "App.nac", VALID_SOURCE);
  std::filesystem::create_directories(scratch.path() / "out");
  const auto result = invoke({"compile", (scratch.path() / "App.nac").string(),
                              "--out", (scratch.path() / "out").string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.unwritable-output") != std::string::npos);
  CHECK(entriesOf(scratch.path()).size() == 2);
  CHECK(entriesOf(scratch.path() / "out").empty());
}

TEST_CASE("the output must not be the source file")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "App.nac", VALID_SOURCE);
  const auto source = scratch.path() / "App.nac";
  const auto result =
      invoke({"compile", source.string(), "--out", source.string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.usage") != std::string::npos);
  CHECK(readBytes(source) == VALID_SOURCE);
}

TEST_CASE("a source over the size limit exits 2 with cli.source-too-large")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "big.nac",
            std::string(static_cast<std::size_t>(MAX_SOURCE_FILE_BYTES) + 1,
                        ' '));
  const auto result = invoke({"compile", (scratch.path() / "big.nac").string(),
                              "--out", (scratch.path() / "x.blob").string()});
  CHECK(result.code == 2);
  CHECK(result.out.empty());
  CHECK(result.err.find("cli.source-too-large") != std::string::npos);
}

TEST_CASE("compile without --out, with two sources, or with --out last is a "
          "usage error")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "App.nac", VALID_SOURCE);
  const auto source = (scratch.path() / "App.nac").string();
  for (const auto& arguments :
       std::vector<std::vector<std::string>>{{"compile", source},
                                             {"compile", source, source,
                                              "--out", "x.blob"},
                                             {"compile", source, "--out"},
                                             {"compile"}}) {
    const auto result = invoke(arguments);
    CHECK(result.code == 2);
    CHECK(result.out.empty());
    CHECK(result.err.find("cli.usage") != std::string::npos);
  }
}
