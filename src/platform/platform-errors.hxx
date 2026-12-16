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
}
