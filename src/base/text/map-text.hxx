#pragma once

#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <utf8proc.h>

namespace nacar::text_detail
{
using MapFunction = utf8proc_ssize_t (*)(const utf8proc_uint8_t*,
                                         utf8proc_ssize_t, utf8proc_uint8_t**,
                                         unsigned int);

struct MapTextSpec
{
  std::string_view text;
  unsigned int options;
  MapFunction map;
};

Result<std::string> mapText(MapTextSpec spec);
}
