#include "base/text/map-text.hxx"

#include <nacar/base/error/result.hxx>
#include <nacar/base/text/normalize.hxx>
#include <nacar/base/text/text-errors.hxx>
#include <nacar/base/text/utf8.hxx>
#include <string>
#include <string_view>
#include <utf8proc.h>

namespace nacar
{
namespace
{
constexpr unsigned int NFC_OPTIONS = UTF8PROC_STABLE | UTF8PROC_COMPOSE;
constexpr unsigned int FOLD_OPTIONS = NFC_OPTIONS | UTF8PROC_CASEFOLD;

Result<std::string> mapValid(std::string_view text, unsigned int options)
{
  if (!isValidUtf8(text)) {
    return fail(text_errors::INVALID_UTF8);
  }
  return text_detail::mapText(text_detail::MapTextSpec{.text = text,
                                                       .options = options,
                                                       .map = utf8proc_map});
}
}

Result<std::string> normalizeNfc(std::string_view text)
{
  return mapValid(text, NFC_OPTIONS);
}

Result<std::string> foldCase(std::string_view text)
{
  return mapValid(text, FOLD_OPTIONS);
}
}
