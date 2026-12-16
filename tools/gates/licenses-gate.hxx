#pragma once

#include "gates/violation.hxx"

#include <filesystem>
#include <nacar/base/error/result.hxx>
#include <vector>

namespace nacar::gates
{
Result<std::vector<Violation>> checkLicenses(const std::filesystem::path& root);
}
