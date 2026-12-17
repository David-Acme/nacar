#pragma once

namespace nacar::test
{
const char* defaultLeakSuppressions() asm("__lsan_default_suppressions");
const char* defaultThreadSuppressions() asm("__tsan_default_suppressions");
}
