#pragma once

#include "text/fonts/font-query.hxx"

#include <windows.h>

#include <dwrite_3.h>
#include <nacar/base/error/result.hxx>

namespace nacar::text::fonts::dwrite
{
Result<void> axesOf(IDWriteFontFace* face, FontFile& out);
}
