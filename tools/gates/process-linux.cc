#include "gates/gate-errors.hxx"
#include "gates/process.hxx"

#include <array>
#include <cerrno>
#include <cstddef>
#include <fcntl.h>
#include <nacar/base/error/result.hxx>
#include <spawn.h>
#include <string>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace nacar::gates
{
namespace
{
constexpr auto READ_END = 0;
constexpr auto WRITE_END = 1;
constexpr auto READ_CHUNK = std::size_t{4096};
constexpr auto STATUS_SIGNAL_MASK = 0x7Fu;
constexpr auto STATUS_EXIT_SHIFT = 8u;
constexpr auto STATUS_EXIT_MASK = 0xFFu;
constexpr auto NOT_EXITED = -1;

bool readAll(int descriptor, std::string& output)
{
  auto buffer = std::array<char, READ_CHUNK>{};
  while (true) {
    const auto count = read(descriptor, buffer.data(), buffer.size());
    if (count > 0) {
      output.append(buffer.data(), static_cast<std::size_t>(count));
    }
    else if (count == 0) {
      return true;
    }
    else if (errno != EINTR) {
      return false;
    }
  }
}

bool waitForExit(pid_t pid, int& status)
{
  while (waitpid(pid, &status, 0) == -1) {
    if (errno != EINTR) {
      return false;
    }
  }
  return true;
}
}

bool measurementSupported()
{
  return true;
}

Result<ProcessResult> runProcess(const ProcessRequest& request)
{
  auto programName = request.program.string();
  auto descriptors = std::array<int, 2>{};
  if (pipe2(descriptors.data(), O_CLOEXEC) != 0) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                "cannot create a pipe for " + programName);
  }

  auto actions = posix_spawn_file_actions_t{};
  if (posix_spawn_file_actions_init(&actions) != 0) {
    close(descriptors[READ_END]);
    close(descriptors[WRITE_END]);
    return fail(gate_errors::MEASUREMENT_FAILED,
                "cannot prepare the start of " + programName);
  }
  posix_spawn_file_actions_adddup2(&actions, descriptors[WRITE_END],
                                   STDOUT_FILENO);

  auto arguments = request.arguments;
  auto argv = std::vector<char*>{programName.data()};
  for (auto& argument : arguments) {
    argv.push_back(argument.data());
  }
  argv.push_back(nullptr);

  auto environment = request.environment;
  auto envp = std::vector<char*>{};
  for (auto& entry : environment) {
    envp.push_back(entry.data());
  }
  envp.push_back(nullptr);

  auto pid = pid_t{0};
  const auto spawned = posix_spawnp(&pid, programName.c_str(), &actions,
                                    nullptr, argv.data(), envp.data());
  posix_spawn_file_actions_destroy(&actions);
  close(descriptors[WRITE_END]);
  if (spawned != 0) {
    close(descriptors[READ_END]);
    return fail(gate_errors::MEASUREMENT_FAILED, "cannot start " + programName);
  }

  auto output = std::string{};
  const auto readOk = readAll(descriptors[READ_END], output);
  close(descriptors[READ_END]);

  auto status = 0;
  if (!waitForExit(pid, status)) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                "cannot wait for " + programName);
  }
  if (!readOk) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                "cannot read the output of " + programName);
  }

  auto result = ProcessResult{};
  const auto bits = static_cast<unsigned>(status);
  const auto exitedNormally = (bits & STATUS_SIGNAL_MASK) == 0u;
  result.exitCode =
      exitedNormally
          ? static_cast<int>((bits >> STATUS_EXIT_SHIFT) & STATUS_EXIT_MASK)
          : NOT_EXITED;
  result.output = std::move(output);
  return result;
}
}
