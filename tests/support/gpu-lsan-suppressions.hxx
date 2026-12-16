#pragma once

namespace nacar::test
{
const char* defaultLeakSuppressions() asm("__lsan_default_suppressions");
void pinLoadedObjects();
}
