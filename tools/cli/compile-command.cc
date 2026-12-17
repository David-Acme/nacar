#include "cli/compile-command.hxx"

#include "cli/cli-errors.hxx"
#include "cli/console.hxx"
#include "cli/diagnostic.hxx"
#include "cli/project-files.hxx"
#include "cli/source-diagnostics.hxx"
#include "compiler/emit/emit.hxx"
#include "runtime/vm/blob.hxx"
#include "runtime/vm/verifier.hxx"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <tl/expected.hpp>
#include <vector>

namespace nacar::cli
{
namespace
{
constexpr int EXIT_COMPILED = 0;
constexpr int EXIT_DIAGNOSTICS = 1;
constexpr int EXIT_ERROR = 2;
constexpr std::string_view OUT_OPTION = "--out";
constexpr std::string_view USAGE_DETAIL = "compile <source.nac> --out <file>";
constexpr std::string_view CURRENT_DIRECTORY = ".";
constexpr std::string_view TEMPORARY_INFIX = ".tmp-";
constexpr unsigned HIGH_WORD_SHIFT = 32U;

struct CompileArguments
{
  std::string_view source;
  std::string_view out;
};

Result<CompileArguments>
parseArguments(std::span<const std::string_view> arguments)
{
  auto parsed = CompileArguments{};
  auto sourceSeen = false;
  auto outSeen = false;
  for (auto index = std::size_t{1}; index < arguments.size(); ++index) {
    const auto argument = arguments[index];
    if (argument == OUT_OPTION) {
      if (outSeen || index + 1 == arguments.size()) {
        return fail(cli_errors::USAGE, std::string{USAGE_DETAIL});
      }
      outSeen = true;
      ++index;
      parsed.out = arguments[index];
    }
    else if (argument.starts_with('-') || sourceSeen) {
      return fail(cli_errors::USAGE, std::string{USAGE_DETAIL});
    }
    else {
      sourceSeen = true;
      parsed.source = argument;
    }
  }
  if (!sourceSeen || !outSeen) {
    return fail(cli_errors::USAGE, std::string{USAGE_DETAIL});
  }
  return parsed;
}

int reportError(const Console& console, const Error& error)
{
  printError(console, error);
  return EXIT_ERROR;
}

Result<void> verifyBlob(std::span<const std::uint8_t> bytes,
                        std::string_view file)
{
  auto decoded = vm::decodeBlob(bytes);
  if (!decoded) {
    return fail(cli_errors::INVALID_BLOB,
                std::string{file} + ": " +
                    std::string{decoded.error().definition->code});
  }
  auto verified = vm::verifyProgram(*decoded);
  if (!verified) {
    return fail(cli_errors::INVALID_BLOB,
                std::string{file} + ": " +
                    std::string{verified.error().definition->code});
  }
  return {};
}

Result<void> replaceFile(const std::filesystem::path& target,
                         const std::vector<std::uint8_t>& bytes)
{
  auto directory = target.parent_path();
  if (directory.empty()) {
    directory = std::filesystem::path{CURRENT_DIRECTORY};
  }
  auto device = std::random_device{};
  const auto nonce = (static_cast<std::uint64_t>(device()) << HIGH_WORD_SHIFT) |
                     static_cast<std::uint64_t>(device());
  const auto temporary =
      directory / (target.filename().string() + std::string{TEMPORARY_INFIX} +
                   std::to_string(nonce));
  auto stream = std::ofstream{temporary, std::ios::binary};
  if (!stream) {
    return fail(cli_errors::UNWRITABLE_OUTPUT, target.string());
  }
  for (const auto byte : bytes) {
    stream.put(static_cast<char>(byte));
  }
  stream.close();
  auto error = std::error_code{};
  if (!stream) {
    std::filesystem::remove(temporary, error);
    return fail(cli_errors::UNWRITABLE_OUTPUT, target.string());
  }
  std::filesystem::rename(temporary, target, error);
  if (error) {
    const auto reason = error.message();
    std::filesystem::remove(temporary, error);
    return fail(cli_errors::UNWRITABLE_OUTPUT, target.string() + ": " + reason);
  }
  return {};
}
}

int runCompile(std::span<const std::string_view> arguments,
               const Console& console)
{
  const auto parsed = parseArguments(arguments);
  if (!parsed) {
    return reportError(console, parsed.error());
  }
  const auto source = std::filesystem::path{parsed->source};
  const auto output = std::filesystem::path{parsed->out};
  if (auto checked = checkRegularFile(source); !checked) {
    return reportError(console, checked.error());
  }
  auto error = std::error_code{};
  if (std::filesystem::equivalent(source, output, error) && !error) {
    return reportError(console,
                       Error{.definition = &cli_errors::USAGE,
                             .detail = "the output must not be the source",
                             .fields = {}});
  }
  const auto text = readSource(source);
  if (!text) {
    return reportError(console, text.error());
  }
  const auto name = std::string{parsed->source};
  const auto analysis = analyzeSource(name, *text);
  if (!analysis) {
    return reportError(console, analysis.error());
  }
  const auto diagnostics = sourceDiagnostics(name, *text, *analysis);
  if (!diagnostics) {
    return reportError(console, diagnostics.error());
  }
  if (!diagnostics->empty()) {
    printDiagnostics(console.err, *diagnostics);
    return EXIT_DIAGNOSTICS;
  }
  const auto program = emit::emitProgram(analysis->parsed, analysis->checked);
  if (!program) {
    return reportError(console, withSource(program.error(), name));
  }
  const auto bytes = vm::encodeBlob(*program);
  if (!bytes) {
    return reportError(console, withSource(bytes.error(), name));
  }
  if (auto verified = verifyBlob(*bytes, name); !verified) {
    return reportError(console, verified.error());
  }
  if (auto written = replaceFile(output, *bytes); !written) {
    return reportError(console, written.error());
  }
  return EXIT_COMPILED;
}
}
