#include "gpu-lsan-suppressions.hxx"

#if defined(NACAR_PIN_LOADED_MODULES)
#include "gpu/device.hxx"

#include <catch2/catch_test_run_info.hpp>
#include <catch2/interfaces/catch_interfaces_reporter.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>
#include <cstddef>
#include <cstdlib>
#include <dlfcn.h>
#include <link.h>
#endif

namespace nacar::test
{
const char* defaultLeakSuppressions()
{
  return "leak:libvulkan.so.1\n"
         "leak:libvulkan_lvp.so\n";
}

#if defined(NACAR_PIN_LOADED_MODULES)
namespace
{
void pinLoadedModules()
{
  dl_iterate_phdr(
      [](dl_phdr_info* info, std::size_t, void*) -> int {
        if (info->dlpi_name != nullptr && info->dlpi_name[0] != '\0') {
          dlopen(info->dlpi_name, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
        }
        return 0;
      },
      nullptr);
}

void pinVulkanModules()
{
  if (std::getenv("VK_DRIVER_FILES") == nullptr) {
    setenv("VK_DRIVER_FILES", NACAR_LAVAPIPE_MANIFEST, 0);
  }
  const auto device = nacar::gpu::Device::create(
      nacar::gpu::DeviceParameters{.validation = false});
  if (device) {
    pinLoadedModules();
  }
}

struct PinVulkanModules final : Catch::EventListenerBase
{
  using EventListenerBase::EventListenerBase;
  void testRunStarting(Catch::TestRunInfo const&) override
  {
    pinVulkanModules();
  }
};
CATCH_REGISTER_LISTENER(PinVulkanModules)
}
#endif
}
