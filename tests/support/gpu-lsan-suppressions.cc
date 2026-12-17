#include "gpu-lsan-suppressions.hxx"

#if defined(NACAR_PIN_LOADED_MODULES)
#include <catch2/catch_test_run_info.hpp>
#include <catch2/interfaces/catch_interfaces_reporter.hpp>
#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>
#include <cstdlib>
#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <nacar/base/json/json.hxx>
#include <sstream>
#include <string>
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
std::string libraryPath(const std::filesystem::path& manifest,
                        const std::string& library)
{
  if (library.find('/') == std::string::npos ||
      std::filesystem::path{library}.is_absolute()) {
    return library;
  }
  return (manifest.parent_path() / library).string();
}

void pinIcdLibrary(const std::filesystem::path& manifest)
{
  const std::ifstream input{manifest};
  if (!input) {
    return;
  }
  std::stringstream stream;
  stream << input.rdbuf();
  const auto contents = stream.str();
  const auto document = nacar::json::parse(contents);
  if (!document) {
    return;
  }
  const auto icd = document->root().member("ICD");
  if (!icd) {
    return;
  }
  const auto library = icd->member("library_path");
  if (!library) {
    return;
  }
  const auto name = library->string();
  if (!name) {
    return;
  }
  const auto resolved = libraryPath(manifest, std::string{*name});
  dlopen(resolved.c_str(), RTLD_NOW | RTLD_NODELETE);
}

void pinVulkanModules()
{
  dlopen("libvulkan.so.1", RTLD_NOW | RTLD_NODELETE);
  const auto* driverFiles = std::getenv("VK_DRIVER_FILES");
  if (driverFiles == nullptr) {
    return;
  }
  std::istringstream entries{driverFiles};
  for (std::string entry; std::getline(entries, entry, ':');) {
    if (!entry.empty()) {
      pinIcdLibrary(entry);
    }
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
