#include "base/locale/locale-icu.hxx"
#include "base/locale/locale-platform.hxx"

#include <windows.h>

#include <bit>
#include <memory>
#include <nacar/base/locale/locale-errors.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>

namespace nacar
{
namespace
{
class ModuleHandle final : public icu::LibraryHandles
{
public:
  explicit ModuleHandle(HMODULE module) : module_{module} {}

  ~ModuleHandle() override { FreeLibrary(module_); }

  ModuleHandle(const ModuleHandle&) = delete;
  ModuleHandle& operator=(const ModuleHandle&) = delete;

private:
  HMODULE module_;
};
}

Result<std::unique_ptr<LocaleBackend>>
openPlatformBackend(const SystemLibraryNames&)
{
  const auto module =
      LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (module == nullptr) {
    return fail(locale_errors::BACKEND_UNAVAILABLE,
                "LoadLibraryExW icu.dll failed with " +
                    std::to_string(GetLastError()));
  }
  auto handles = std::make_unique<ModuleHandle>(module);
  auto resolve = [module](std::string_view name) -> void* {
    return std::bit_cast<void*>(
        GetProcAddress(module, std::string{name}.c_str()));
  };
  return icu::openIcuBackend(resolve, std::move(handles));
}
}
