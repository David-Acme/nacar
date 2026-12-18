#pragma once

#include <cstddef>

namespace nacar::test
{
std::size_t allocationCount();
void recordSdlSite();
void recordCallSites(bool on);
void printCallSites();
}
