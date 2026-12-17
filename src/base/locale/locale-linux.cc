#include "base/locale/locale-backend.hxx"
#include "base/locale/locale-icu.hxx"
#include "base/locale/locale-platform.hxx"

#include <cstdint>
#include <dlfcn.h>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale-errors.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <utility>

namespace nacar
{
namespace
{
inline constexpr std::int32_t ICU_MIN_MAJOR = 58;
inline constexpr std::int32_t ICU_MAX_MAJOR = 99;
inline constexpr std::string_view ICU_COMMON_PREFIX = "u_";
inline constexpr int OPEN_FLAGS = RTLD_NOW | RTLD_LOCAL | RTLD_NODELETE;

class DlHandles final : public icu::LibraryHandles
{
public:
  DlHandles(void* common, void* i18n) : common_{common}, i18n_{i18n} {}
  DlHandles(DlHandles&&) = delete;
  DlHandles& operator=(DlHandles&&) = delete;

  ~DlHandles() override
  {
    dlclose(i18n_);
    dlclose(common_);
  }

  DlHandles(const DlHandles&) = delete;
  DlHandles& operator=(const DlHandles&) = delete;

private:
  void* common_;
  void* i18n_;
};

struct LibraryPair
{
  std::string common;
  std::string i18n;
  std::optional<std::int32_t> major;
};

std::string versioned(std::string_view name, std::int32_t major)
{
  return std::string{name} + "." + std::to_string(major);
}

std::optional<std::int32_t> probeMajor(void* common)
{
  for (auto major = ICU_MAX_MAJOR; major >= ICU_MIN_MAJOR; --major) {
    const auto symbol = "u_getVersion_" + std::to_string(major);
    if (dlsym(common, symbol.c_str()) != nullptr) {
      return major;
    }
  }
  return std::nullopt;
}

struct ResolverSpec
{
  void* common;
  void* i18n;
  std::string suffix;
};

icu::SymbolResolver resolverFor(ResolverSpec spec)
{
  return [common = spec.common, i18n = spec.i18n,
          suffix = std::move(spec.suffix)](std::string_view name) -> void* {
    const auto symbol = std::string{name} + suffix;
    void* library = name.starts_with(ICU_COMMON_PREFIX) ? common : i18n;
    return dlsym(library, symbol.c_str());
  };
}

Result<std::unique_ptr<LocaleBackend>> loadPair(const LibraryPair& pair)
{
  void* common = dlopen(pair.common.c_str(), OPEN_FLAGS);
  if (common == nullptr) {
    return fail(locale_errors::BACKEND_UNAVAILABLE,
                "cannot open " + pair.common);
  }
  void* i18n = dlopen(pair.i18n.c_str(), OPEN_FLAGS);
  if (i18n == nullptr) {
    dlclose(common);
    return fail(locale_errors::BACKEND_UNAVAILABLE, "cannot open " + pair.i18n);
  }
  const auto major = pair.major ? pair.major : probeMajor(common);
  if (!major) {
    dlclose(i18n);
    dlclose(common);
    return fail(locale_errors::BACKEND_UNAVAILABLE,
                "no u_getVersion_N symbol in " + pair.common);
  }
  auto handles = std::make_unique<DlHandles>(common, i18n);
  const auto suffix = "_" + std::to_string(*major);
  return icu::openIcuBackend(resolverFor(ResolverSpec{.common = common,
                                                      .i18n = i18n,
                                                      .suffix = suffix}),
                             std::move(handles));
}
}

Result<std::unique_ptr<LocaleBackend>>
openPlatformBackend(const SystemLibraryNames& names)
{
  for (auto major = ICU_MAX_MAJOR; major >= ICU_MIN_MAJOR; --major) {
    auto loaded = loadPair(LibraryPair{.common = versioned(names.common, major),
                                       .i18n = versioned(names.i18n, major),
                                       .major = major});
    if (loaded) {
      return std::move(*loaded);
    }
  }
  return loadPair(LibraryPair{.common = std::string{names.common},
                              .i18n = std::string{names.i18n},
                              .major = std::nullopt});
}
}
