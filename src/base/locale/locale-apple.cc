#include "base/locale/locale-backend.hxx"
#include "base/locale/locale-platform.hxx"

#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>

namespace nacar
{
Result<std::unique_ptr<LocaleBackend>>
openPlatformBackend(const SystemLibraryNames&)
{
  return fail(
      locale_errors::BACKEND_UNAVAILABLE,
      "CoreFoundation and NSListFormatter are not implemented on Apple yet");
}
}
