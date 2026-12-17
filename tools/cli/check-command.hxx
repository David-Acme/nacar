#pragma once

#include "cli/cli-errors.hxx"
#include "cli/console.hxx"

#include <cstdint>
#include <istream>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <span>
#include <string>
#include <string_view>

namespace nacar::cli
{
inline constexpr std::uintmax_t MAX_MANIFEST_BYTES = 1'048'576;

Result<std::string> readBoundedText(
    std::istream& input, std::uintmax_t limit,
    const ErrorDefinition& tooLarge = cli_errors::MANIFEST_TOO_LARGE);

int runCheck(std::span<const std::string_view> arguments,
             const Console& console);
}
