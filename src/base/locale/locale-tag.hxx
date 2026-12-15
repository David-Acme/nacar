#pragma once

#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace nacar::locale_detail
{
Result<std::string> canonicalLocale(std::string_view locale);
}
