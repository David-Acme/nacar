#include <nacar/nacar.h>

nacar_version nacar_version_get(void)
{
  return nacar_version{.major = NACAR_VERSION_MAJOR,
                       .minor = NACAR_VERSION_MINOR,
                       .patch = NACAR_VERSION_PATCH};
}
