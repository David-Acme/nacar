#include "text/fonts/font-backend.hxx"
#include "text/fonts/fonts-errors.hxx"

#include <memory>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::text::fonts
{
namespace
{
inline constexpr const char* NOT_IMPLEMENTED =
    "the Core Text backend is not implemented yet";

class UnavailableBackend final : public FontBackend
{
public:
  Result<void> open() override
  {
    return fail(fonts_errors::BACKEND_UNAVAILABLE, NOT_IMPLEMENTED);
  }

  Result<void> systemUiFont(const FontQuery&, FontFile&) override
  {
    return fail(fonts_errors::BACKEND_UNAVAILABLE, NOT_IMPLEMENTED);
  }

  Result<void> findFont(const FontQuery&, FontFile&) override
  {
    return fail(fonts_errors::BACKEND_UNAVAILABLE, NOT_IMPLEMENTED);
  }

  Result<void> fallbackFonts(const FallbackQuery&,
                             std::vector<FontFile>&) override
  {
    return fail(fonts_errors::BACKEND_UNAVAILABLE, NOT_IMPLEMENTED);
  }
};
}

std::unique_ptr<FontBackend> openPlatformBackend()
{
  return std::make_unique<UnavailableBackend>();
}
}
