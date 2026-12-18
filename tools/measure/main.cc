#include "measure/measure-errors.hxx"
#include "measure/measure-run.hxx"

#include <charconv>
#include <chrono>
#include <cstdint>
#include <fmt/base.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace nacar::measure
{
namespace
{
constexpr auto EXIT_MEASURED = 0;
constexpr auto EXIT_FAILED = 2;
constexpr auto DEFAULT_TIMEOUT_SECONDS = std::uint64_t{30};
constexpr auto MAX_SECONDS = std::uint64_t{86400};
constexpr auto DECIMAL_BASE = 10;
constexpr auto IDLE_OPTION = std::string_view{"--idle-seconds"};
constexpr auto TIMEOUT_OPTION = std::string_view{"--timeout-seconds"};
constexpr auto SEPARATOR = std::string_view{"--"};

std::optional<std::uint64_t> parseSeconds(std::string_view text)
{
  auto value = std::uint64_t{0};
  const auto* last = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), last, value, DECIMAL_BASE);
  if (text.empty() || parsed.ec != std::errc{} || parsed.ptr != last ||
      value == 0 || value > MAX_SECONDS) {
    return std::nullopt;
  }
  return value;
}

Result<MeasureRequest> parseArguments(int argc, char* const* argv)
{
  auto idle = std::optional<std::uint64_t>{};
  auto timeout = DEFAULT_TIMEOUT_SECONDS;
  auto index = 1;
  while (index < argc && std::string_view{argv[index]} != SEPARATOR) {
    const auto option = std::string_view{argv[index]};
    if (index + 1 >= argc) {
      return fail(measure_errors::USAGE,
                  std::string{option} + " needs a value");
    }
    const auto value = parseSeconds(argv[index + 1]);
    if (!value) {
      return fail(measure_errors::USAGE,
                  std::string{option} +
                      " needs a whole number of seconds from 1 to " +
                      std::to_string(MAX_SECONDS));
    }
    if (option == IDLE_OPTION) {
      idle = value;
    }
    else if (option == TIMEOUT_OPTION) {
      timeout = *value;
    }
    else {
      return fail(measure_errors::USAGE,
                  "unknown option " + std::string{option});
    }
    index += 2;
  }
  if (index >= argc || !idle || index + 1 >= argc) {
    return fail(measure_errors::USAGE,
                "--idle-seconds and a program after -- are required");
  }
  auto request = MeasureRequest{};
  request.program = argv[index + 1];
  request.idleWindow = std::chrono::seconds{static_cast<std::int64_t>(*idle)};
  request.timeout = std::chrono::seconds{static_cast<std::int64_t>(timeout)};
  for (auto position = index + 2; position < argc; ++position) {
    request.arguments.emplace_back(argv[position]);
  }
  return request;
}

void printError(const Error& error)
{
  if (error.detail.empty()) {
    fmt::print(stderr, "nacar-measure: {}\n", error.definition->message);
    return;
  }
  fmt::print(stderr, "nacar-measure: {}: {}\n", error.definition->message,
             error.detail);
}

int runMain(int argc, char* const* argv)
{
  const auto request = parseArguments(argc, argv);
  if (!request) {
    printError(request.error());
    return EXIT_FAILED;
  }
  const auto measured = runMeasurement(*request);
  if (!measured) {
    printError(measured.error());
    return EXIT_FAILED;
  }
  fmt::print("{}", formatMetrics(*measured));
  if (!measured->idleWakeups) {
    fmt::print(stderr,
               "nacar-measure: idle-wakeups is pending on this platform, "
               "see docs/decisions/0038-process-measurement-harness.md\n");
  }
  return EXIT_MEASURED;
}
}
}

int main(int argc, char* const* argv)
{
  return nacar::measure::runMain(argc, argv);
}
