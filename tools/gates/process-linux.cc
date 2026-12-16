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

bool waitForExit(pid_t pid, siginfo_t& info)
{
  while (waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED) == -1) {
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

  auto info = siginfo_t{};
  if (!waitForExit(pid, info)) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                "cannot wait for " + programName);
  }
  if (!readOk) {
    return fail(gate_errors::MEASUREMENT_FAILED,
                "cannot read the output of " + programName);
  }
  switch (info.si_code) {
    case CLD_EXITED: {
      auto result = ProcessResult{};
      result.exitCode = info.si_status;
      result.output = std::move(output);
      return result;
    }
    case CLD_KILLED:
    case CLD_DUMPED:
      return fail(gate_errors::MEASUREMENT_FAILED,
                  programName + " was killed by signal " +
                      std::to_string(info.si_status));
    default:
      return fail(gate_errors::MEASUREMENT_FAILED,
                  "unexpected wait code " + std::to_string(info.si_code) +
                      " for " + programName);
  }
}
}
