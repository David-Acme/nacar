#include "platform/events.hxx"
#include "platform/platform.hxx"

#include <memory>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace
{
using nacar::platform::Event;
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;

void callFromOtherThread(Platform& platform)
{
  auto worker = std::thread{
      [&platform] { static_cast<void>(platform.skippedEventCount()); }};
  worker.join();
}

void destroyOnOtherThread(std::unique_ptr<Platform> platform)
{
  auto worker =
      std::thread{[owned = std::move(platform)]() mutable { owned.reset(); }};
  worker.join();
}
}

int main(int argc, char* const* argv)
{
  if (argc != 2) {
    return 2;
  }
  const auto scenario = std::string_view{argv[1]};
  auto started = Platform::start(PlatformDesc{.videoDriver = "offscreen"});
  if (!started) {
    return 1;
  }
  auto platform = std::move(*started);
  if (scenario == "control") {
    auto events = std::vector<Event>{};
    static_cast<void>(platform.pollEvents(events));
    return 0;
  }
  if (scenario == "cross-thread-call") {
    callFromOtherThread(platform);
    return 0;
  }
  if (scenario == "cross-thread-destroy") {
    destroyOnOtherThread(std::make_unique<Platform>(std::move(platform)));
    return 0;
  }
  return 2;
}
