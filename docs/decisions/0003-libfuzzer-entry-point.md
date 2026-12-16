# 0003. libFuzzer entry point name

Status: Accepted, 2026-12-14.

## Context

libFuzzer calls the symbol `LLVMFuzzerTestOneInput`, declared with C linkage.
The name is fixed by the runtime and cannot be changed to lowerCamelCase.
`readability-identifier-naming` would flag it in every fuzz target.

## Decision

`readability-identifier-naming.FunctionIgnoredRegexp` in `.clang-tidy` ignores
exactly `^LLVMFuzzerTestOneInput$`. Every other function keeps the lowerCamelCase
rule. No `NOLINT` is used.
