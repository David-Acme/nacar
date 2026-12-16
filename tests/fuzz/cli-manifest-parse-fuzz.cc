#include "cli/cli-errors.hxx"
#include "cli/manifest-rules.hxx"
#include "cli/manifest.hxx"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <nacar/base/validate/rules.hxx>
#include <string>

namespace
{
constexpr std::int64_t MIN_ANDROID_SDK = 29;

void require(bool condition)
{
  if (!condition) {
    std::abort();
  }
}

void checkManifest(const nacar::cli::Manifest& manifest)
{
  require(nacar::cli::reverseDns().check(manifest.app.id) == nullptr);
  require(nacar::cli::coreVersion().check(manifest.app.version) == nullptr);
  require(nacar::notBlank().check(manifest.app.name) == nullptr);
  if (manifest.app.edition) {
    require(nacar::cli::editionYear().check(*manifest.app.edition) == nullptr);
  }
  if (manifest.app.theme) {
    require(nacar::notBlank().check(*manifest.app.theme) == nullptr);
  }
  for (const auto& entry : manifest.rules.imports) {
    require(nacar::notBlank().check(entry.from) == nullptr);
    for (const auto& allowed : entry.allow) {
      require(nacar::notBlank().check(allowed) == nullptr);
    }
  }
  for (const auto& plugin : manifest.plugins) {
    require(nacar::cli::pluginName().check(plugin.name) == nullptr);
  }
  if (manifest.platforms.android && manifest.platforms.android->minSdk) {
    require(*manifest.platforms.android->minSdk >= MIN_ANDROID_SDK);
  }
  if (manifest.platforms.ios && manifest.platforms.ios->minVersion) {
    require(nacar::cli::iosVersion().check(
                *manifest.platforms.ios->minVersion) == nullptr);
  }
}

void checkIssues(const nacar::cli::ManifestIssues& issues)
{
  require(!issues.empty());
  for (const auto& issue : issues) {
    require(issue.definition != nullptr);
    require(!issue.definition->code.empty());
    require((issue.line == 0) == (issue.column == 0));
    require(issue.path.empty() ==
            (issue.definition == &nacar::cli_errors::TOML_SYNTAX));
  }
  if (issues.front().definition == &nacar::cli_errors::TOML_SYNTAX) {
    require(issues.size() == 1);
  }
}
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size)
{
  const auto text = std::string(data, data + size);
  const auto result = nacar::cli::parseManifest(text);
  if (result) {
    checkManifest(*result);
  }
  else {
    checkIssues(result.error());
  }
  return 0;
}
