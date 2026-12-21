#include "gates/process.hxx"

#include <cstdlib>
#include <string>
#include <vector>

namespace nacar::gates
{
std::vector<std::string> measurementEnvironment()
{
  const auto* path = std::getenv("PATH");
  auto environment =
      std::vector<std::string>{std::string{"PATH="} +
                                   (path == nullptr ? "/usr/bin:/bin" : path),
                               "LC_ALL=C"};
  const auto* drivers = std::getenv("VK_DRIVER_FILES");
  if (drivers != nullptr) {
    environment.push_back(std::string{"VK_DRIVER_FILES="} + drivers);
  }
  return environment;
}
}
