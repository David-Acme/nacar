#pragma once

#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace nacar::text::fonts
{
struct FontFileFace
{
  std::vector<std::string> postScriptNames;
};

Result<std::vector<FontFileFace>> readFontFileFaces(const std::string& path);
}
