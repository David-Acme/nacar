#include "gpu-lsan-suppressions.hxx"

#include <cstddef>
#if defined(NACAR_PIN_LOADED_MODULES)
#include <dlfcn.h>
#include <link.h>
#endif

namespace nacar::test
{
namespace
{
#if defined(NACAR_PIN_LOADED_MODULES)
int pinObject(dl_phdr_info* info, std::size_t, void*)
{
  if (info->dlpi_name != nullptr && info->dlpi_name[0] != '\0') {
    dlopen(info->dlpi_name, RTLD_NOW | RTLD_NOLOAD | RTLD_NODELETE);
  }
  return 0;
}
#endif
}

const char* defaultLeakSuppressions()
{
  return "leak:libvulkan.so.1\n"
         "leak:libvulkan_lvp.so\n";
}

void pinLoadedObjects()
{
#if defined(NACAR_PIN_LOADED_MODULES)
  dl_iterate_phdr(pinObject, nullptr);
#endif
}
}
