#pragma once

#include <chrono>
#include <optional>
#include <string_view>

namespace nacar::measure_probe
{
bool reportAvailable();
bool writeRecord(std::string_view line);
void installQuitRequest();
void ignoreQuitRequest();
bool waitForQuitRequest(std::optional<std::chrono::milliseconds> timeout);
}
