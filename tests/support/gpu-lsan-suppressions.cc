#include "gpu-lsan-suppressions.hxx"

namespace nacar::test
{
const char* defaultLeakSuppressions()
{
  return "leak:VULKAN_INTERNAL_CreateInstance\n"
         "leak:VULKAN_INTERNAL_DeterminePhysicalDevice\n"
         "leak:asan_thread_start\n";
}
}
