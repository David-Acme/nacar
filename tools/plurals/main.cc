#include "plurals/plurals.hxx"

#include <filesystem>
#include <fmt/base.h>
#include <fstream>
#include <ios>
#include <iterator>
#include <optional>
#include <string>

namespace nacar::plural_pack
{
namespace
{
constexpr int EXIT_PACKED = 0;
constexpr int EXIT_FAILED = 1;
constexpr int EXIT_USAGE = 2;
constexpr int ARGUMENT_COUNT = 4;

std::optional<std::string> readText(const char* path)
{
  auto input = std::ifstream{std::filesystem::path{path}, std::ios::binary};
  if (!input) {
    return std::nullopt;
  }
  return std::string{std::istreambuf_iterator<char>{input},
                     std::istreambuf_iterator<char>{}};
}

int runPack(int argc, char* const* argv)
{
  if (argc != ARGUMENT_COUNT) {
    fmt::print(stderr,
               "usage: nacar-plurals <cldr-plurals.xml> <cldr-ordinals.xml> "
               "<output-file>\n");
    return EXIT_USAGE;
  }
  const auto cardinal = readText(argv[1]);
  const auto ordinal = readText(argv[2]);
  if (!cardinal || !ordinal) {
    fmt::print(stderr, "nacar-plurals: cannot read the input XML\n");
    return EXIT_FAILED;
  }
  const auto packed = packPlurals(*cardinal, *ordinal);
  if (!packed) {
    fmt::print(stderr, "nacar-plurals: {}: {}\n",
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
    fmt::print(stderr, "nacar-plurals: cannot write {}\n", argv[3]);
    return EXIT_FAILED;
  }
  return EXIT_PACKED;
}
}
}

int main(int argc, char* const* argv)
{
  return nacar::plural_pack::runPack(argc, argv);
}
