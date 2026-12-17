#include "gpu/headless-video.hxx"

#include <SDL3/SDL_hints.h>

namespace nacar::gpu
{
namespace
{
constexpr const char* METAL_VIDEO_DRIVER = "cocoa";
constexpr const char* BACKGROUND_APP = "1";
}

void requestHeadlessVideo()
{
  SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, METAL_VIDEO_DRIVER,
                          SDL_HINT_OVERRIDE);
  SDL_SetHintWithPriority(SDL_HINT_MAC_BACKGROUND_APP, BACKGROUND_APP,
                          SDL_HINT_OVERRIDE);
}

void releaseHeadlessVideoRequest()
{
  SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
  SDL_ResetHint(SDL_HINT_MAC_BACKGROUND_APP);
}
}
