#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <nacar/base/error/error-definition.hxx>
#include <optional>
#include <string>
#include <string_view>
#include <tl/expected.hpp>
#include <variant>
#include <vector>

namespace nacar::cli
{
enum class TokenMode : std::uint8_t
{
  strict
};

enum class CommentMode : std::uint8_t
{
  forbid
};

enum class PreviewMode : std::uint8_t
{
  required
};

enum class AccessibilityMode : std::uint8_t
{
  strict
};

struct AppSection
{
  std::string name;
  std::string id;
  std::string version;
  std::optional<std::string> edition;
  std::optional<std::string> theme;
};

struct RuleImport
{
  std::string from;
  std::vector<std::string> allow;
};

struct RulesSection
{
  TokenMode tokens = TokenMode::strict;
  CommentMode comments = CommentMode::forbid;
  PreviewMode previews = PreviewMode::required;
  AccessibilityMode accessibility = AccessibilityMode::strict;
  std::vector<RuleImport> imports;
};

struct PluginOptions
{
  std::map<std::string, std::string> values;
};

using PluginSetting = std::variant<bool, std::string, PluginOptions>;

struct Plugin
{
  std::string name;
  PluginSetting setting;
};

struct AndroidSection
{
  std::optional<std::int64_t> minSdk;
};

struct IosSection
{
  std::optional<std::string> minVersion;
};

struct PlatformsSection
{
  std::optional<AndroidSection> android;
  std::optional<IosSection> ios;
};

struct Manifest
{
  AppSection app;
  RulesSection rules;
  std::vector<Plugin> plugins;
  PlatformsSection platforms;
};

struct ManifestIssue
{
  std::string path;
  const ErrorDefinition* definition = nullptr;
  std::size_t line = 0;
  std::size_t column = 0;
};

using ManifestIssues = std::vector<ManifestIssue>;
using ManifestResult = tl::expected<Manifest, ManifestIssues>;

ManifestResult parseManifest(std::string_view text);
}
