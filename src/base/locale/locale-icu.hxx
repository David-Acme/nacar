#pragma once

#include "base/locale/locale-backend.hxx"

#include <functional>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <string_view>

namespace nacar::icu
{
struct DateFormatOpaque;
struct PatternGeneratorOpaque;
struct NumberFormatOpaque;
struct ListFormatterOpaque;

using SymbolResolver = std::function<void*(std::string_view)>;

class LibraryHandles
{
public:
  virtual ~LibraryHandles() = default;
};

Result<std::unique_ptr<LocaleBackend>>
openIcuBackend(const SymbolResolver& resolve,
               std::unique_ptr<LibraryHandles> handles);
}
