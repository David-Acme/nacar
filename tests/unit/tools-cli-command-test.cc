#include "cli-invoke.hxx"
#include "cli/check-command.hxx"
#include "cli/cli-errors.hxx"
#include "cli/cli.hxx"
#include "path-lock.hxx"
#include "scratch-directory.hxx"
#if defined(NACAR_TEST_WINDOWS)
#include "cli/project-files.hxx"
#include "named-pipe.hxx"
#endif

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <ios>
#include <nacar/base/error/error-definition.hxx>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#if defined(NACAR_HAS_MKFIFO)
#include <cerrno>
#include <sys/stat.h>
#endif

namespace
{
using nacar::cli::MAX_MANIFEST_BYTES;
using nacar::cli::versionText;
using nacar::test_support::invoke;
using nacar::test_support::ReadLock;
using nacar::test_support::ScratchDirectory;
using nacar::test_support::StatLock;
using nacar::test_support::writeFile;

constexpr std::string_view VALID = "[app]\nname = \"app\"\n"
                                   "id = \"dev.example.app\"\n"
                                   "version = \"1.2.3\"\n";
constexpr std::string_view INVALID = "[app]\nname = \"app\"\nid = \"dev\"\n"
                                     "version = \"1.2.3\"\n";

std::string manifestPath(const ScratchDirectory& scratch)
{
  return (scratch.path() / "nacar.toml").string();
}

class WorkingDirectory
{
public:
  explicit WorkingDirectory(const std::filesystem::path& directory)
      : saved_{std::filesystem::current_path()}
  {
    std::filesystem::current_path(directory);
  }

  WorkingDirectory(const WorkingDirectory&) = delete;
  WorkingDirectory& operator=(const WorkingDirectory&) = delete;
  WorkingDirectory(WorkingDirectory&&) = delete;
  WorkingDirectory& operator=(WorkingDirectory&&) = delete;

  ~WorkingDirectory() { std::filesystem::current_path(saved_); }

private:
  std::filesystem::path saved_;
};

std::string expectedVersion()
{
  return std::to_string(NACAR_VERSION_MAJOR) + "." +
         std::to_string(NACAR_VERSION_MINOR) + "." +
         std::to_string(NACAR_VERSION_PATCH);
}
}

TEST_CASE("nacar --version prints the version of the C ABI and exits 0")
{
  const auto result = invoke({"--version"});
  CHECK(result.code == 0);
  CHECK(result.out == "nacar " + expectedVersion() + "\n");
  CHECK(versionText() == expectedVersion());
}

TEST_CASE("nacar --version with extra arguments is a usage error")
{
  const auto result = invoke({"--version", "x"});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.usage") != std::string::npos);
}

TEST_CASE("nacar --help and help list the commands and exit 0")
{
  for (const auto* flag : {"--help", "help"}) {
    const auto result = invoke({flag});
    CHECK(result.code == 0);
    CHECK(result.out.find("check [path]") != std::string::npos);
    CHECK(result.out.find("--version") != std::string::npos);
    CHECK(result.err.empty());
  }
}

TEST_CASE("help with extra arguments is a usage error")
{
  const auto result = invoke({"help", "check"});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.usage") != std::string::npos);
}

TEST_CASE("no arguments prints the help to stderr and exits 2")
{
  const auto result = invoke({});
  CHECK(result.code == 2);
  CHECK(result.out.empty());
  CHECK(result.err.find("usage: nacar") != std::string::npos);
}

TEST_CASE("an unknown subcommand exits 2 with cli.unknown-command")
{
  const auto result = invoke({"frobnicate"});
  CHECK(result.code == 2);
  CHECK(result.out.empty());
  CHECK(result.err.find("cli.unknown-command") != std::string::npos);
  CHECK(result.err.find("frobnicate") != std::string::npos);
}

TEST_CASE("check on a valid file exits 0 and prints nothing")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml", VALID);
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 0);
  CHECK(result.out.empty());
  CHECK(result.err.empty());
}

TEST_CASE("check on an invalid file exits 1 and prints every problem")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml",
            std::string{INVALID} +
                "extra = 1\n[platforms.android]\nmin-sdk = 28\n");
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 1);
  CHECK(result.err.empty());
  CHECK(result.out.find("app.id: Application id must be reverse-DNS") !=
        std::string::npos);
  CHECK(result.out.find("[cli.invalid-id]") != std::string::npos);
  CHECK(result.out.find("app.extra: Key is not part of the manifest format "
                        "[cli.unknown-key]") != std::string::npos);
  CHECK(result.out.find("platforms.android.min-sdk: Outside the allowed range "
                        "[validate.out-of-range]") != std::string::npos);
}

TEST_CASE("a TOML syntax error is printed with its file, line and column")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml", "[app]\nname = \"x\"\nid = \n");
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 1);
  CHECK(result.out.find(manifestPath(scratch) + ":3:6: ") == 0);
  CHECK(result.out.find("[cli.toml-syntax]") != std::string::npos);
}

TEST_CASE("check on a missing file exits 2 with cli.missing-file")
{
  const auto scratch = ScratchDirectory{};
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 2);
  CHECK(result.out.empty());
  CHECK(result.err.find("cli.missing-file") != std::string::npos);
}

TEST_CASE("check on a directory reads the nacar.toml inside it")
{
  const auto valid = ScratchDirectory{};
  writeFile(valid.path() / "nacar.toml", VALID);
  CHECK(invoke({"check", valid.path().string()}).code == 0);

  const auto invalid = ScratchDirectory{};
  writeFile(invalid.path() / "nacar.toml", INVALID);
  CHECK(invoke({"check", invalid.path().string()}).code == 1);
}

TEST_CASE("check on a directory without a nacar.toml exits 2")
{
  const auto scratch = ScratchDirectory{};
  const auto result = invoke({"check", scratch.path().string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.missing-file") != std::string::npos);
}

TEST_CASE("check with more than one path is a usage error")
{
  const auto result = invoke({"check", "a", "b"});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.usage") != std::string::npos);
}

TEST_CASE("check on a file the process cannot read exits 2")
{
  const auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "nacar.toml";
  writeFile(file, VALID);
  const auto lock = ReadLock{file};
  if (!lock.enforced()) {
    SKIP("the process can still read a file without read permission");
  }
  const auto result = invoke({"check", file.string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.unreadable-file") != std::string::npos);
}

TEST_CASE("check on a nacar.toml that is a directory exits 2 with "
          "cli.not-regular-file")
{
  const auto scratch = ScratchDirectory{};
  std::filesystem::create_directories(scratch.path() / "nacar.toml");
  const auto result = invoke({"check", scratch.path().string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.not-regular-file") != std::string::npos);
}

#if defined(NACAR_HAS_MKFIFO)
TEST_CASE("check on a FIFO exits 2 with cli.not-regular-file")
{
  const auto scratch = ScratchDirectory{};
  const auto fifo = scratch.path() / "nacar.toml";
  if (mkfifo(fifo.c_str(), S_IRUSR | S_IWUSR) != 0) {
    const auto saved = errno;
    FAIL("mkfifo failed with errno " << saved);
  }
  const auto result = invoke({"check", fifo.string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.not-regular-file") != std::string::npos);
}
#elif defined(NACAR_TEST_WINDOWS)
TEST_CASE("check on a FIFO exits 2 with cli.not-regular-file")
{
  const auto pipe = nacar::test_support::PipeServer{
      nacar::test_support::PipeState::available};
  REQUIRE(pipe.valid());
  const auto result = invoke({"check", pipe.name().string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.not-regular-file") != std::string::npos);
}
#endif

TEST_CASE("check on a character device exits 2 with cli.not-regular-file")
{
  const auto result = invoke({"check", NACAR_CHARACTER_DEVICE_PATH});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.not-regular-file") != std::string::npos);
}

#if defined(NACAR_TEST_WINDOWS)
TEST_CASE("a named pipe with a free instance is not a regular file")
{
  const auto pipe = nacar::test_support::PipeServer{
      nacar::test_support::PipeState::available};
  REQUIRE(pipe.valid());
  const auto checked = nacar::cli::checkRegularFile(pipe.name());
  REQUIRE_FALSE(checked.has_value());
  CHECK(nacar::is(checked.error(), nacar::cli_errors::NOT_REGULAR_FILE));
}

TEST_CASE("check on a named pipe whose only instance is busy exits 2 with "
          "cli.not-regular-file")
{
  const auto pipe =
      nacar::test_support::PipeServer{nacar::test_support::PipeState::busy};
  REQUIRE(pipe.valid());
  const auto result = invoke({"check", pipe.name().string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.not-regular-file") != std::string::npos);
}

TEST_CASE("check on a path Windows does not allow exits 2 with "
          "cli.unreadable-file")
{
  const auto result = invoke({"check", "nacar?.toml"});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.unreadable-file") != std::string::npos);
}

#endif

TEST_CASE("check on a file below a directory the process cannot search exits "
          "2 with cli.unreadable-file")
{
  const auto scratch = ScratchDirectory{};
  const auto file = scratch.path() / "locked" / "nacar.toml";
  writeFile(file, VALID);
  const auto lock = StatLock{file};
  if (!lock.enforced()) {
    SKIP("the process can still stat a file in a directory it cannot search");
  }
  const auto result = invoke({"check", file.string()});
  CHECK(result.code == 2);
  CHECK(result.err.find("cli.unreadable-file") != std::string::npos);
}

TEST_CASE("a manifest of exactly the size limit is accepted")
{
  const auto scratch = ScratchDirectory{};
  auto text = std::string{VALID};
  text.resize(static_cast<std::size_t>(MAX_MANIFEST_BYTES), ' ');
  writeFile(scratch.path() / "nacar.toml", text);
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 0);
  CHECK(result.err.empty());
}

TEST_CASE("a manifest one byte over the size limit exits 2 with "
          "cli.manifest-too-large")
{
  const auto scratch = ScratchDirectory{};
  auto text = std::string{VALID};
  text.resize(static_cast<std::size_t>(MAX_MANIFEST_BYTES) + 1, ' ');
  writeFile(scratch.path() / "nacar.toml", text);
  const auto result = invoke({"check", manifestPath(scratch)});
  CHECK(result.code == 2);
  CHECK(result.out.empty());
  CHECK(result.err.find("cli.manifest-too-large") != std::string::npos);
}

TEST_CASE("a bounded read of exactly the limit returns every byte")
{
  const auto limit = static_cast<std::size_t>(MAX_MANIFEST_BYTES);
  auto input = std::istringstream{std::string(limit, 'a')};
  const auto text = nacar::cli::readBoundedText(input, MAX_MANIFEST_BYTES);
  REQUIRE(text.has_value());
  CHECK(text->size() == limit);
}

TEST_CASE("a bounded read one byte over the limit is too large")
{
  auto input = std::istringstream{
      std::string(static_cast<std::size_t>(MAX_MANIFEST_BYTES) + 1, 'a')};
  const auto text = nacar::cli::readBoundedText(input, MAX_MANIFEST_BYTES);
  REQUIRE_FALSE(text.has_value());
  CHECK(nacar::is(text.error(), nacar::cli_errors::MANIFEST_TOO_LARGE));
}

TEST_CASE("a bounded read of a stream with badbit set is unreadable")
{
  auto input = std::istringstream{std::string{VALID}};
  input.setstate(std::ios::badbit);
  const auto text = nacar::cli::readBoundedText(input, MAX_MANIFEST_BYTES);
  REQUIRE_FALSE(text.has_value());
  CHECK(nacar::is(text.error(), nacar::cli_errors::UNREADABLE_FILE));
}

TEST_CASE("check with no path reads the nacar.toml of the current directory")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml", VALID);
  const auto restore = WorkingDirectory{scratch.path()};
  const auto result = invoke({"check"});
  CHECK(result.code == 0);
  CHECK(result.out.empty());
  CHECK(result.err.empty());
}

TEST_CASE("check with no path reports an invalid nacar.toml in the current "
          "directory with exit 1")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml", INVALID);
  const auto restore = WorkingDirectory{scratch.path()};
  const auto result = invoke({"check"});
  CHECK(result.code == 1);
  CHECK(result.out.find("[cli.invalid-id]") != std::string::npos);
}

TEST_CASE("a syntax error line has the position and no empty path")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml", "[app]\nname = \"x\"\nid = \n");
  const auto result = invoke({"check", manifestPath(scratch)});
  const auto expected =
      manifestPath(scratch) +
      ":3:6: " + std::string{nacar::cli_errors::TOML_SYNTAX.message} + " [" +
      std::string{nacar::cli_errors::TOML_SYNTAX.code} + "]\n";
  CHECK(result.out == expected);
}

TEST_CASE("a missing key is printed with its file and path and no position")
{
  const auto scratch = ScratchDirectory{};
  writeFile(scratch.path() / "nacar.toml",
            "[app]\nname = \"app\"\nid = \"dev.example.app\"\n");
  const auto result = invoke({"check", manifestPath(scratch)});
  const auto expected =
      manifestPath(scratch) +
      ": app.version: " + std::string{nacar::cli_errors::MISSING_KEY.message} +
      " [" + std::string{nacar::cli_errors::MISSING_KEY.code} + "]\n";
  CHECK(result.out == expected);
}

TEST_CASE("a usage error line names the message, the code and the detail")
{
  const auto result = invoke({"--version", "x"});
  const auto expected =
      "nacar: " + std::string{nacar::cli_errors::USAGE.message} + " [" +
      std::string{nacar::cli_errors::USAGE.code} +
      "]: --version takes no arguments\n";
  CHECK(result.err == expected);
}
