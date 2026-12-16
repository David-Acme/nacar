#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::memory_errors
{
inline constexpr ErrorDefinition
    ZERO_SIZE{.code = "memory.zero-size",
              .message = "A request must ask for at least one element or byte"};

inline constexpr ErrorDefinition
    SIZE_OVERFLOW{.code = "memory.size-overflow",
                  .message =
                      "The requested size does not fit in the address space"};

inline constexpr ErrorDefinition
    ALIGNMENT_NOT_POWER_OF_TWO{.code = "memory.alignment-not-power-of-two",
                               .message =
                                   "The alignment must be a power of two"};

inline constexpr ErrorDefinition ARENA_CAPACITY{
    .code = "memory.arena-capacity",
    .message = "The arena has no room for the request within its maximum "
               "capacity"};

inline constexpr ErrorDefinition
    SLOT_MAP_FULL{.code = "memory.slot-map-full",
                  .message =
                      "The slot map has no free index left for another value"};

inline constexpr ErrorDefinition
    CHANNEL_CAPACITY{.code = "memory.channel-capacity",
                     .message = "The channel capacity must be a power of two"};

inline constexpr ErrorDefinition FRAME_OPEN{
    .code = "memory.frame-open",
    .message = "A frame is already open, publish it before beginning another"};

inline constexpr ErrorDefinition
    FRAME_NOT_OPEN{.code = "memory.frame-not-open",
                   .message = "No frame is open to publish"};

inline constexpr ErrorDefinition
    FRAME_BUSY{.code = "memory.frame-busy",
               .message =
                   "No frame arena is free, the consumer still holds both"};

inline constexpr ErrorDefinition
    FRAME_NOT_HELD{.code = "memory.frame-not-held",
                   .message = "The consumer does not hold that frame: take it "
                              "before releasing it, and release it once"};

inline constexpr ErrorDefinition
    FRAME_QUEUE_FULL{.code = "memory.frame-queue-full",
                     .message =
                         "The hand-off queue has no room for another frame"};
}
