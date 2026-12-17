#pragma once

#include <nacar/base/error/error-definition.hxx>

namespace nacar::runtime_errors
{
inline constexpr ErrorDefinition
    CYCLE{.code = "runtime.cycle",
          .message = "Cycle in the reactive graph, expected every derived "
                     "cell to depend only on cells that do not depend on it"};

inline constexpr ErrorDefinition
    UNKNOWN_CELL{.code = "runtime.unknown-cell",
                 .message = "Unknown cell, expected a cell id returned by "
                            "addSource or addDerived"};

inline constexpr ErrorDefinition
    EDGE_INTO_SOURCE{.code = "runtime.edge-into-source",
                     .message = "Edge into a source, expected only derived "
                                "cells to read other cells"};

inline constexpr ErrorDefinition
    NOT_A_SOURCE{.code = "runtime.not-a-source",
                 .message = "Not a source, expected a source cell to write, "
                            "derived cells change only through their bindings"};

inline constexpr ErrorDefinition
    NO_TRANSACTION{.code = "runtime.no-transaction",
                   .message = "No open transaction, expected begin before "
                              "write, read or commit"};

inline constexpr ErrorDefinition
    TRANSACTION_OPEN{.code = "runtime.transaction-open",
                     .message = "Transaction already open, expected commit "
                                "before begin"};

inline constexpr ErrorDefinition
    WRITE_AFTER_READ{.code = "runtime.write-after-read",
                     .message = "Write after read, expected every write of a "
                                "transaction before its first derived read"};
}
