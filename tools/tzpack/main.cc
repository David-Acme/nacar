#include "tzpack.hxx"

#include <filesystem>
#include <fmt/base.h>
#include <fstream>
#include <ios>
#include <nacar/base/error/result.hxx>
#include <string_view>
#include <vector>

namespace nacar::tzpack
{
namespace
{
constexpr int EXIT_PACKED = 0;
constexpr int EXIT_FAILED = 1;
constexpr int EXIT_USAGE = 2;
constexpr int ARGUMENT_COUNT = 4;

int runPack(int argc, char* const* argv)
{
  if (argc != ARGUMENT_COUNT) {
    fmt::print(
        stderr,
        "usage: nacar-tzpack <zic-output-dir> <version> <output-file>\n");
    return EXIT_USAGE;
  }
  const auto packed = packZoneTree(std::filesystem::path{argv[1]}, argv[2]);
  if (!packed) {
    fmt::print(stderr, "nacar-tzpack: {}: {}\n",
               packed.error().definition->message, packed.error().detail);
    return EXIT_FAILED;
  }
  auto output = std::ofstream{std::filesystem::path{argv[3]},
                              std::ios::binary | std::ios::trunc};
  for (const auto value : *packed) {
    output.put(static_cast<char>(value));
  }
  output.close();
  if (!output) {
    fmt::print(stderr, "nacar-tzpack: cannot write {}\n", argv[3]);
    return EXIT_FAILED;
  }
  return EXIT_PACKED;
}
}
}

int main(int argc, char* const* argv)
{
  return nacar::tzpack::runPack(argc, argv);
}
