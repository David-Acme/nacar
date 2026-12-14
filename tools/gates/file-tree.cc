#include "file-tree.hxx"
#include "gate-errors.hxx"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace nacar::gates
{
namespace
{
bool isSkipped(std::string_view relative)
{
  return relative == ".git" || relative == "build" || relative == "tests/gates";
}
}

Result<std::vector<std::string>> listFiles(const std::filesystem::path& root)
{
  auto ec = std::error_code{};
  if (!std::filesystem::is_directory(root, ec) || ec) {
    return fail(gate_errors::UNREADABLE_DIRECTORY, root.string());
  }
  auto iterator = std::filesystem::recursive_directory_iterator{root, ec};
  if (ec) {
    return fail(gate_errors::UNREADABLE_DIRECTORY, root.string());
  }
  auto files = std::vector<std::string>{};
  const auto end = std::filesystem::recursive_directory_iterator{};
  while (iterator != end) {
    const auto& entry = *iterator;
    const auto relative =
        std::filesystem::relative(entry.path(), root, ec).generic_string();
    if (ec) {
      return fail(gate_errors::UNREADABLE_DIRECTORY, entry.path().string());
    }
    if (entry.is_directory(ec) && isSkipped(relative)) {
      iterator.disable_recursion_pending();
    } else if (entry.is_regular_file(ec)) {
      files.push_back(relative);
    }
    iterator.increment(ec);
    if (ec) {
      return fail(gate_errors::UNREADABLE_DIRECTORY, root.string());
    }
  }
  std::ranges::sort(files);
  return files;
}

Result<std::string> readFile(const std::filesystem::path& file)
{
  auto stream = std::ifstream{file, std::ios::binary};
  if (!stream) {
    return fail(gate_errors::UNREADABLE_FILE, file.string());
  }
  return std::string{std::istreambuf_iterator<char>{stream},
                     std::istreambuf_iterator<char>{}};
}
}
