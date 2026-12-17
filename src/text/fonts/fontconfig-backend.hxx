#pragma once

#include "text/fonts/font-backend.hxx"

#include <memory>
#include <string_view>

namespace nacar::text::fonts
{
std::unique_ptr<FontBackend> openFontconfigFrom(std::string_view library);
}
