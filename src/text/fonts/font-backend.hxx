#pragma once

#include "text/fonts/font-query.hxx"

#include <memory>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::text::fonts
{
class FontBackend
{
public:
  virtual ~FontBackend() = default;

  virtual Result<void> open() = 0;
  virtual Result<void> systemUiFont(const FontQuery& query, FontFile& out) = 0;
  virtual Result<void> findFont(const FontQuery& query, FontFile& out) = 0;
  virtual Result<void> fallbackFonts(const FallbackQuery& query,
                                     std::vector<FontFile>& out) = 0;
};

std::unique_ptr<FontBackend> openPlatformBackend();
}
