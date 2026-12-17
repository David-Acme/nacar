#include "measure/measure-counters.hxx"
#include "measure/measure-errors.hxx"
#include "measure/measure-platform.hxx"
#include "measure/measure-posix.hxx"

#include <cerrno>
#include <crt_externs.h>
#include <cstdint>
#include <libproc.h>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <optional>
#include <string>
#include <sys/_types/_id_t.h>
#include <sys/_types/_pid_t.h>
#include <sys/resource.h>
#include <sys/signal.h>
#include <sys/wait.h>
#include <tl/expected.hpp>

namespace nacar::measure
{
namespace
{
constexpr auto WAKEUP_KEY = std::uint64_t{0};

Result<rusage_info_v4> usageOf(pid_t pid)
{
  auto usage = rusage_info_v4{};
  if (proc_pid_rusage(pid, RUSAGE_INFO_V4,
                      reinterpret_cast<rusage_info_t*>(&usage)) != 0) {
    return fail(measure_errors::COUNTER_FAILED,
                "proc_pid_rusage failed with errno " + std::to_string(errno));
  }
  return usage;
}
}

bool wakeupsSupported()
{
  return true;
}

bool wakeupsExact()
{
  return true;
}

char** inheritedEnvironment()
{
  return *_NSGetEnviron();
}

Result<ExitInfo> waitForExit(const ChildHandles& child)
{
  const auto pid = static_cast<pid_t>(child.process);
  auto info = siginfo_t{};
  while (waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOWAIT) ==
         -1) {
    if (errno != EINTR) {
      return fail(measure_errors::EXIT_WAIT_FAILED,
                  "waitid failed with errno " + std::to_string(errno));
    }
  }
  const auto usage = usageOf(pid);
  if (!usage) {
    return tl::unexpected<Error>{usage.error()};
  }
  auto exited = reapChild(child);
  if (!exited) {
    return tl::unexpected<Error>{exited.error()};
  }
  exited->peakRssBytes = usage->ri_lifetime_max_phys_footprint;
  return exited;
}

Result<std::optional<std::uint64_t>> livePeakRssBytes(const ChildHandles&)
{
  return std::optional<std::uint64_t>{};
}

Result<WakeupSample> wakeupSample(const ChildHandles& child)
{
  const auto usage = usageOf(static_cast<pid_t>(child.process));
  if (!usage) {
    return tl::unexpected<Error>{usage.error()};
  }
  auto sample = WakeupSample{};
  sample[WAKEUP_KEY] = usage->ri_pkg_idle_wkups + usage->ri_interrupt_wkups;
  return sample;
}
}
