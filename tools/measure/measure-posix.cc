#include "measure/measure-posix.hxx"

#include "measure/measure-errors.hxx"
#include "measure/measure-platform.hxx"

#include <array>
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <fcntl.h>
#include <nacar/base/error/result.hxx>
#include <spawn.h>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace nacar::measure
{
namespace
{
constexpr auto READ_END = 0;
constexpr auto WRITE_END = 1;
constexpr auto REPORT_FD = 3;
constexpr auto ASSIGNMENT = '=';

std::vector<std::string> environmentForChild()
{
  auto entries = std::vector<std::string>{};
  const auto prefix = std::string{REPORT_VARIABLE};
  for (const auto* entry = inheritedEnvironment(); *entry != nullptr; ++entry) {
    const auto text = std::string_view{*entry};
    const auto isReport = text.size() > prefix.size() &&
                          text.starts_with(prefix) &&
                          text[prefix.size()] == ASSIGNMENT;
    if (!isReport) {
      entries.emplace_back(text);
    }
  }
  entries.push_back(prefix + ASSIGNMENT + std::to_string(REPORT_FD));
  return entries;
}

std::vector<char*> pointersTo(std::vector<std::string>& strings)
{
  auto pointers = std::vector<char*>{};
  pointers.reserve(strings.size() + 1U);
  for (auto& text : strings) {
    pointers.push_back(text.data());
  }
  pointers.push_back(nullptr);
  return pointers;
}

Result<void> signalChild(const ChildHandles& child, int signalNumber)
{
  const auto pid = static_cast<pid_t>(child.process);
  if (kill(pid, signalNumber) != 0) {
    return fail(measure_errors::SIGNAL_FAILED,
                "kill failed with errno " + std::to_string(errno));
  }
  return {};
}
}

Result<ExitInfo> reapChild(const ChildHandles& child)
{
  const auto pid = static_cast<pid_t>(child.process);
  auto status = 0;
  while (waitpid(pid, &status, 0) == -1) {
    if (errno != EINTR) {
      return fail(measure_errors::EXIT_WAIT_FAILED,
                  "waitpid failed with errno " + std::to_string(errno));
    }
  }
  auto info = ExitInfo{};
  if (WIFEXITED(status)) {
    info.exitedNormally = true;
    info.code = static_cast<std::uint64_t>(WEXITSTATUS(status));
  }
  else if (WIFSIGNALED(status)) {
    info.code = static_cast<std::uint64_t>(WTERMSIG(status));
  }
  return info;
}

Result<ChildHandles> startChild(const ChildRequest& request)
{
  const auto programName = request.program.string();
  auto descriptors = std::array<int, 2>{};
  if (pipe(descriptors.data()) != 0) {
    return fail(measure_errors::SPAWN_FAILED,
                "cannot create the report pipe for " + programName);
  }
  const auto readEnd = descriptors[READ_END];
  const auto writeEnd = descriptors[WRITE_END];

  auto actions = posix_spawn_file_actions_t{};
  if (posix_spawn_file_actions_init(&actions) != 0) {
    close(readEnd);
    close(writeEnd);
    return fail(measure_errors::SPAWN_FAILED,
                "cannot prepare the start of " + programName);
  }
  posix_spawn_file_actions_addclose(&actions, readEnd);
  posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null",
                                   O_RDONLY, 0);
  posix_spawn_file_actions_adddup2(&actions, STDERR_FILENO, STDOUT_FILENO);
  posix_spawn_file_actions_adddup2(&actions, writeEnd, REPORT_FD);
  if (writeEnd != REPORT_FD) {
    posix_spawn_file_actions_addclose(&actions, writeEnd);
  }

  auto arguments = std::vector<std::string>{programName};
  arguments.insert(arguments.end(), request.arguments.begin(),
                   request.arguments.end());
  auto argv = pointersTo(arguments);
  auto environment = environmentForChild();
  auto envp = pointersTo(environment);

  auto pid = pid_t{0};
  const auto spawned = posix_spawnp(&pid, programName.c_str(), &actions,
                                    nullptr, argv.data(), envp.data());
  posix_spawn_file_actions_destroy(&actions);
  close(writeEnd);
  if (spawned != 0) {
    close(readEnd);
    return fail(measure_errors::SPAWN_FAILED, "cannot start " + programName);
  }
  return ChildHandles{.process = static_cast<std::uintptr_t>(pid),
                      .report = static_cast<std::uintptr_t>(readEnd),
                      .quit = 0};
}

Result<std::size_t> readReport(const ChildHandles& child, char* buffer,
                               std::size_t size)
{
  const auto descriptor = static_cast<int>(child.report);
  while (true) {
    const auto count = read(descriptor, buffer, size);
    if (count >= 0) {
      return static_cast<std::size_t>(count);
    }
    if (errno != EINTR) {
      return fail(measure_errors::REPORT_READ_FAILED,
                  "read failed with errno " + std::to_string(errno));
    }
  }
}

Result<void> requestQuit(const ChildHandles& child)
{
  return signalChild(child, SIGTERM);
}

Result<void> forceStop(const ChildHandles& child)
{
  return signalChild(child, SIGKILL);
}

Result<void> closeChild(const ChildHandles& child)
{
  if (close(static_cast<int>(child.report)) != 0) {
    return fail(measure_errors::REPORT_READ_FAILED,
                "close failed with errno " + std::to_string(errno));
  }
  return {};
}

}
