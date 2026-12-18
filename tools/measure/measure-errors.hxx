#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::measure_errors
{
inline constexpr ErrorDefinition
    USAGE{.code = "measure.usage",
          .message =
              "Usage: nacar-measure --idle-seconds N [--timeout-seconds T] "
              "-- <program> [args...]"};

inline constexpr ErrorDefinition
    SPAWN_FAILED{.code = "measure.spawn-failed",
                 .message =
                     "The program could not be started with its report pipe"};

inline constexpr ErrorDefinition SIGNAL_FAILED{
    .code = "measure.signal-failed",
    .message = "The quit or stop signal could not be sent to the program"};

inline constexpr ErrorDefinition
    REPORT_READ_FAILED{.code = "measure.report-read-failed",
                       .message = "The report pipe could not be read"};

inline constexpr ErrorDefinition FIRST_FRAME_TIMEOUT{
    .code = "measure.first-frame-timeout",
    .message = "The program did not report its first frame within the timeout"};

inline constexpr ErrorDefinition FIRST_FRAME_MISSING{
    .code = "measure.first-frame-missing",
    .message = "The program exited before it reported its first frame"};

inline constexpr ErrorDefinition QUIT_TIMEOUT{
    .code = "measure.quit-timeout",
    .message = "The program did not report its frames and exit within the "
               "timeout after the quit request"};

inline constexpr ErrorDefinition
    FRAMES_MISSING{.code = "measure.frames-missing",
                   .message = "The program exited without its frames record"};

inline constexpr ErrorDefinition RECORD_MALFORMED{
    .code = "measure.record-malformed",
    .message = "The program wrote a report record that the protocol does not "
               "define"};

inline constexpr ErrorDefinition
    RECORD_ORDER{.code = "measure.record-order",
                 .message = "A report record arrived out of order"};

inline constexpr ErrorDefinition
    CHILD_EXITED_EARLY{.code = "measure.child-exited-early",
                       .message = "The program exited during the idle window"};

inline constexpr ErrorDefinition CHILD_FAILED{
    .code = "measure.child-failed",
    .message = "The program exited with an error or was killed by a signal"};

inline constexpr ErrorDefinition
    EXIT_WAIT_FAILED{.code = "measure.exit-wait-failed",
                     .message =
                         "The exit of the program could not be collected"};

inline constexpr ErrorDefinition
    COUNTER_FAILED{.code = "measure.counter-failed",
                   .message = "A process counter could not be read"};

inline constexpr ErrorDefinition
    COUNTER_DECREASED{.code = "measure.counter-decreased",
                      .message =
                          "A process counter went down during the idle window"};

inline constexpr ErrorDefinition FRAMES_DECREASED{
    .code = "measure.frames-decreased",
    .message = "The frames record is below the frame count of the first frame"};
}
