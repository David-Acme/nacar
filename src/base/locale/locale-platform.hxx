#pragma once

#include "base/locale/locale-backend.hxx"

#include <memory>
#include <nacar/base/error/result.hxx>
#include <nacar/base/locale/locale.hxx>
#include <string_view>

namespace nacar
{
struct SystemLibraryNames
{
  std::string_view common = "libicuuc.so";
  std::string_view i18n = "libicui18n.so";
};

Result<std::unique_ptr<LocaleBackend>>
openPlatformBackend(const SystemLibraryNames& names);
Result<LocaleFormatter>
openSystemLocaleFormatterFrom(const SystemLibraryNames& names);
}
