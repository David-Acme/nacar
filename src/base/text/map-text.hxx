#pragma once

#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <utf8proc.h>

namespace nacar::text_detail
{
struct MapCall
{
  const utf8proc_uint8_t* text;
  utf8proc_ssize_t length;
  utf8proc_uint8_t** destination;
  unsigned int options;
};

using MapFunction = utf8proc_ssize_t (*)(const MapCall&);

utf8proc_ssize_t utf8procMap(const MapCall& call);

struct MapTextSpec
{
  std::string_view text;
  unsigned int options;
  MapFunction map;
};

Result<std::string> mapText(MapTextSpec spec);
}
