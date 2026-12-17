#include "gpu/headless-video.hxx"

#include <SDL3/SDL_hints.h>

namespace nacar::gpu
{
namespace
{
constexpr const char* HEADLESS_VIDEO_DRIVER = "offscreen";
}

void requestHeadlessVideo()
{
  SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, HEADLESS_VIDEO_DRIVER,
                          SDL_HINT_OVERRIDE);
}

void releaseHeadlessVideoRequest()
{
  SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
}
}
