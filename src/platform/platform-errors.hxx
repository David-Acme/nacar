#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::platform_errors
{
inline constexpr ErrorDefinition ALREADY_STARTED{
    .code = "platform.already-started",
    .message = "The video subsystem is already started in this process"};

inline constexpr ErrorDefinition
    NOT_STARTED{.code = "platform.not-started",
                .message = "The platform is not started or was moved from"};

inline constexpr ErrorDefinition
    WRONG_THREAD{.code = "platform.wrong-thread",
                 .message = "The platform may be used only on the thread that "
                            "started it"};

inline constexpr ErrorDefinition
    INIT_FAILED{.code = "platform.init-failed",
                .message =
                    "SDL could not start the video and events subsystems"};

inline constexpr ErrorDefinition DRIVER_MISMATCH{
    .code = "platform.driver-mismatch",
    .message = "SDL started a video driver other than the one requested"};

inline constexpr ErrorDefinition
    NO_DISPLAY{.code = "platform.no-display",
               .message =
                   "No display server could be reached and no video driver was "
                   "named"};

inline constexpr ErrorDefinition INVALID_WINDOW_SIZE{
    .code = "platform.invalid-window-size",
    .message = "A window size must be a whole number of logical units from 1 "
               "to 16384"};

inline constexpr ErrorDefinition
    INVALID_TEXT{.code = "platform.invalid-text",
                 .message = "Text must be valid UTF-8 without NUL bytes"};

inline constexpr ErrorDefinition
    INVALID_TIMEOUT{.code = "platform.invalid-timeout",
                    .message = "A wait timeout must not be negative"};

inline constexpr ErrorDefinition
    UNKNOWN_WINDOW{.code = "platform.unknown-window",
                   .message =
                       "The window id is invalid or its window was destroyed"};

inline constexpr ErrorDefinition
    WINDOW_CREATE_FAILED{.code = "platform.window-create-failed",
                         .message = "SDL could not create the window"};

inline constexpr ErrorDefinition
    WINDOW_FAILED{.code = "platform.window-failed",
                  .message = "SDL could not complete the window operation"};

inline constexpr ErrorDefinition
    CLIPBOARD_UNAVAILABLE{.code = "platform.clipboard-unavailable",
                          .message =
                              "The video driver has no system clipboard"};

inline constexpr ErrorDefinition
    CLIPBOARD_FAILED{.code = "platform.clipboard-failed",
                     .message = "SDL could not access the clipboard"};

inline constexpr ErrorDefinition
    WAKE_UNAVAILABLE{.code = "platform.wake-unavailable",
                     .message = "SDL has no user event type left for wake-ups"};

inline constexpr ErrorDefinition
    WAKE_FAILED{.code = "platform.wake-failed",
                .message = "SDL could not queue the wake-up event"};

inline constexpr ErrorDefinition
    WAIT_FAILED{.code = "platform.wait-failed",
                .message = "SDL could not wait for the next event"};

inline constexpr ErrorDefinition
    INVALID_PIXEL_VIEW{.code = "platform.invalid-pixel-view",
                       .message = "A pixel view needs non-negative size, a "
                                  "stride of at least four bytes per pixel and "
                                  "a buffer of stride times height bytes"};

inline constexpr ErrorDefinition
    SURFACE_MISMATCH{.code = "platform.surface-mismatch",
                     .message = "The pixel view size is not the window surface "
                                "size"};

inline constexpr ErrorDefinition
    INVALID_PRESENT_RECT{.code = "platform.invalid-present-rect",
                         .message = "A presented rect must be non-negative and "
                                    "lie inside the window surface"};
}
