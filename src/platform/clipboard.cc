#include "platform/platform-errors.hxx"
#include "platform/platform-state.hxx"
#include "platform/platform.hxx"

#include <SDL3/SDL_clipboard.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <array>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <tl/expected.hpp>

namespace nacar::platform
{
namespace
{
constexpr auto IN_PROCESS_CLIPBOARD_DRIVERS =
    std::array<std::string_view, 2>{"dummy", "offscreen"};

bool hasSystemClipboard()
{
  const auto* driver = SDL_GetCurrentVideoDriver();
  return driver != nullptr && std::ranges::find(IN_PROCESS_CLIPBOARD_DRIVERS,
                                                std::string_view{driver}) ==
                                  IN_PROCESS_CLIPBOARD_DRIVERS.end();
}
}

Result<std::string> Platform::clipboardText() const
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  if (!hasSystemClipboard()) {
    return fail(platform_errors::CLIPBOARD_UNAVAILABLE);
  }
  const auto text =
      std::unique_ptr<char, decltype(&SDL_free)>{SDL_GetClipboardText(),
                                                 &SDL_free};
  if (!text) {
    return fail(platform_errors::CLIPBOARD_FAILED, SDL_GetError());
  }
  return std::string{text.get()};
}

Result<void> Platform::setClipboardText(std::string_view text)
{
  const auto active = detail::activeState(state_);
  if (!active) {
    return tl::unexpected{active.error()};
  }
  if (!detail::isSafeText(text)) {
    return fail(platform_errors::INVALID_TEXT);
  }
  if (!hasSystemClipboard()) {
    return fail(platform_errors::CLIPBOARD_UNAVAILABLE);
  }
  const auto copy = std::string{text};
  if (!SDL_SetClipboardText(copy.c_str())) {
    return fail(platform_errors::CLIPBOARD_FAILED, SDL_GetError());
  }
  return {};
}
}
