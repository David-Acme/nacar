#pragma once

#include "cli/cli.hxx"
#include "cli/console.hxx"

#include <array>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::test_support
{
using FilePointer = std::unique_ptr<std::FILE, int (*)(std::FILE*)>;

inline FilePointer temporaryFile()
{
  return FilePointer{std::tmpfile(), &std::fclose};
}

inline std::string readAll(std::FILE* file)
{
  if (std::fseek(file, 0, SEEK_SET) != 0) {
    return {};
  }
  auto text = std::string{};
  auto buffer = std::array<char, 256>{};
  auto count = std::size_t{0};
  while ((count = std::fread(buffer.data(), 1, buffer.size(), file)) > 0) {
    text.append(buffer.data(), count);
  }
  return text;
}

struct Invocation
{
  int code = -1;
  std::string out;
  std::string err;
};

inline Invocation invoke(const std::vector<std::string>& arguments)
{
  const auto out = temporaryFile();
  const auto err = temporaryFile();
  const auto views =
      std::vector<std::string_view>{arguments.begin(), arguments.end()};
  const auto console = nacar::cli::Console{.out = out.get(), .err = err.get()};
  auto invocation = Invocation{};
  invocation.code = nacar::cli::run(views, console);
  invocation.out = readAll(out.get());
  invocation.err = readAll(err.get());
  return invocation;
}
}
