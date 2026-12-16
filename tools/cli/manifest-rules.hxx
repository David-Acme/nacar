#pragma once

#include <nacar/base/error/error-definition.hxx>
#include <string_view>

namespace nacar::cli
{
struct ReverseDnsRule
{
  const ErrorDefinition* check(std::string_view value) const;
};

struct CoreVersionRule
{
  const ErrorDefinition* check(std::string_view value) const;
};

struct EditionRule
{
  const ErrorDefinition* check(std::string_view value) const;
};

struct PluginNameRule
{
  const ErrorDefinition* check(std::string_view value) const;
};

struct IosVersionRule
{
  const ErrorDefinition* check(std::string_view value) const;
};

constexpr ReverseDnsRule reverseDns()
{
  return {};
}

constexpr CoreVersionRule coreVersion()
{
  return {};
}

constexpr EditionRule editionYear()
{
  return {};
}

constexpr PluginNameRule pluginName()
{
  return {};
}

constexpr IosVersionRule iosVersion()
{
  return {};
}
}
