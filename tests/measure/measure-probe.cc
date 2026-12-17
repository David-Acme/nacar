#include "measure-probe-platform.hxx"

#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace nacar::measure_probe
{
namespace
{
constexpr auto EXIT_BAD_ARGUMENTS = 64;
constexpr auto DECIMAL_BASE = 10;
constexpr auto FIRST_FRAME_COUNT = std::uint64_t{1};
constexpr auto PAGE_BYTES = std::size_t{4096};

void touchPages(std::vector<std::byte>& memory)
{
  for (auto offset = std::size_t{0}; offset < memory.size();
       offset += PAGE_BYTES) {
    *static_cast<volatile std::byte*>(&memory[offset]) = std::byte{1};
  }
}

struct ProbeOptions
{
  std::uint64_t delayMs = 0;
  std::uint64_t allocateBytes = 0;
  std::optional<std::uint64_t> wakeEveryMs;
  bool neverFirstFrame = false;
  bool exitBeforeFirstFrame = false;
  bool abortAfterFirstFrame = false;
  bool skipFramesRecord = false;
  bool malformedRecord = false;
  bool ignoreQuit = false;
  bool abortOnQuit = false;
  std::uint64_t exitStatus = 0;
};

std::optional<std::uint64_t> numberOf(std::string_view text)
{
  auto value = std::uint64_t{0};
  const auto* last = text.data() + text.size();
  const auto parsed = std::from_chars(text.data(), last, value, DECIMAL_BASE);
  if (parsed.ec != std::errc{} || parsed.ptr != last) {
    return std::nullopt;
  }
  return value;
}

std::optional<ProbeOptions> parseOptions(int argc, char* const* argv)
{
  auto options = ProbeOptions{};
  for (auto index = 1; index < argc; ++index) {
    const auto argument = std::string_view{argv[index]};
    const auto needsValue = argument == "--delay-ms" ||
                            argument == "--allocate-bytes" ||
                            argument == "--wake-every-ms";
    if (needsValue) {
      if (index + 1 >= argc) {
        return std::nullopt;
      }
      const auto value = numberOf(argv[index + 1]);
      if (!value) {
        return std::nullopt;
      }
      index += 1;
      if (argument == "--delay-ms") {
        options.delayMs = *value;
      }
      else if (argument == "--allocate-bytes") {
        options.allocateBytes = *value;
      }
      else {
        options.wakeEveryMs = value;
      }
    }
    else if (argument == "--never-first-frame") {
      options.neverFirstFrame = true;
    }
    else if (argument == "--exit-before-first-frame") {
      options.exitBeforeFirstFrame = true;
    }
    else if (argument == "--abort-after-first-frame") {
      options.abortAfterFirstFrame = true;
    }
    else if (argument == "--skip-frames-record") {
      options.skipFramesRecord = true;
    }
    else if (argument == "--ignore-quit") {
      options.ignoreQuit = true;
    }
    else if (argument == "--abort-on-quit") {
      options.abortOnQuit = true;
    }
    else if (argument == "--malformed-record") {
      options.malformedRecord = true;
    }
    else if (argument == "--exit-status") {
      if (index + 1 >= argc) {
        return std::nullopt;
      }
      const auto value = numberOf(argv[index + 1]);
      if (!value) {
        return std::nullopt;
      }
      options.exitStatus = *value;
      index += 1;
    }
    else {
      return std::nullopt;
    }
  }
  return options;
}
}
}

int main(int argc, char* argv[])
{
  namespace probe = nacar::measure_probe;
  const auto options = probe::parseOptions(argc, argv);
  if (!options) {
    return probe::EXIT_BAD_ARGUMENTS;
  }
  if (!probe::reportAvailable()) {
    return 0;
  }
  probe::installQuitRequest();
  if (options->exitBeforeFirstFrame) {
    return 0;
  }
  if (options->neverFirstFrame) {
    probe::waitForQuitRequest(std::nullopt);
    return 0;
  }
  auto memory = std::vector<std::byte>(options->allocateBytes);
  probe::touchPages(memory);
  if (options->malformedRecord) {
    probe::writeRecord("nonsense\n");
  }
  if (options->delayMs > 0) {
    probe::waitForQuitRequest(std::chrono::milliseconds{options->delayMs});
  }
  if (!probe::writeRecord("first-frame " +
                          std::to_string(probe::FIRST_FRAME_COUNT) + "\n")) {
    return 1;
  }
  if (options->abortAfterFirstFrame) {
    std::abort();
  }
  auto frames = probe::FIRST_FRAME_COUNT;
  if (options->ignoreQuit) {
    probe::ignoreQuitRequest();
  }
  if (options->wakeEveryMs) {
    while (!probe::waitForQuitRequest(
        std::chrono::milliseconds{*options->wakeEveryMs})) {
      frames += 1U;
    }
  }
  else {
    probe::waitForQuitRequest(std::nullopt);
  }
  if (options->abortOnQuit) {
    std::abort();
  }
  if (!options->skipFramesRecord &&
      !probe::writeRecord("frames " + std::to_string(frames) + "\n")) {
    return 1;
  }
  return static_cast<int>(options->exitStatus);
}
