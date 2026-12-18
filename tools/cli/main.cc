#include "cli/cli.hxx"
#include "cli/console.hxx"
#include "sourceFingerprint.hxx"

#include <cstddef>
#include <cstdio>
#include <span>
#include <string_view>
#include <vector>

namespace
{
int printSourceFingerprint()
{
  const auto bytes = nacar::cli::sourceFingerprint().front().bytes;
  const auto written = std::fwrite(bytes.data(), 1, bytes.size(), stdout);
  return written == bytes.size() ? 0 : 1;
}
}

int main(int argc, char* const* argv)
{
  const auto raw = std::span{argv, static_cast<std::size_t>(argc)};
  auto arguments = std::vector<std::string_view>{};
  arguments.reserve(raw.size());
  for (const auto* argument : raw.subspan(1)) {
    arguments.emplace_back(argument);
  }
  if (arguments.size() == 1 && arguments.front() == "--fingerprint") {
    return printSourceFingerprint();
  }
  return nacar::cli::run(arguments,
                         nacar::cli::Console{.out = stdout, .err = stderr});
}
