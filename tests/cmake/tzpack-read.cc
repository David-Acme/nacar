#include "base/time/packed-tzdata.hxx"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fmt/base.h>
#include <fstream>
#include <ios>
#include <iterator>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/base/error/result.hxx>
#include <string>
#include <vector>

namespace
{
constexpr int EXIT_READ = 0;
constexpr int EXIT_FAILED = 1;
constexpr int EXIT_USAGE = 2;
constexpr int ARGUMENT_COUNT = 2;

std::vector<std::uint8_t> readAll(const std::filesystem::path& file)
{
  auto input = std::ifstream{file, std::ios::binary};
  const auto text = std::string{std::istreambuf_iterator<char>{input},
                                std::istreambuf_iterator<char>{}};
  auto bytes = std::vector<std::uint8_t>{};
  for (const auto value : text) {
    bytes.push_back(static_cast<std::uint8_t>(value));
  }
  return bytes;
}
}

int main(int argc, char* const* argv)
{
  if (argc != ARGUMENT_COUNT) {
    fmt::print(stderr, "usage: nacar-test-tzpack-read <packed-file>\n");
    return EXIT_USAGE;
  }
  const auto bytes = readAll(std::filesystem::path{argv[1]});
  const auto tzdata = nacar::tz_detail::parsePackedTzdata(bytes);
  if (!tzdata) {
    fmt::print(stderr, "nacar-test-tzpack-read: {}\n",
               tzdata.error().definition->message);
    return EXIT_FAILED;
  }
  for (const auto& zone : tzdata->zones) {
    fmt::print("{}\n", zone.name);
  }
  return EXIT_READ;
}
