namespace nacar::test
{
const char* defaultLeakSuppressions() asm("__lsan_default_suppressions");
const char* defaultLeakSuppressions()
{
  return "leak:VULKAN_INTERNAL_CreateInstance\n"
         "leak:VULKAN_INTERNAL_DeterminePhysicalDevice\n"
         "leak:asan_thread_start\n";
}
}
