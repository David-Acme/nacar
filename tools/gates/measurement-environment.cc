#include "gates/process.hxx"

#include <cstdlib>
#include <string>
#include <vector>

namespace nacar::gates
{
std::vector<std::string> measurementEnvironment()
{
  const auto* path = std::getenv("PATH");
  return {std::string{"PATH="} + (path == nullptr ? "/usr/bin:/bin" : path),
          "LC_ALL=C"};
}
}
