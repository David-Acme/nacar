#include "path-lock.hxx"

#include <filesystem>
#include <fstream>
#include <memory>
#include <system_error>

namespace nacar::test_support
{
namespace
{
struct SavedPermissions
{
  std::filesystem::path path;
  std::filesystem::perms original;
};

SavedPermissions restrictTo(const std::filesystem::path& target,
                            std::filesystem::perms mode)
{
  auto error = std::error_code{};
  const auto original = std::filesystem::status(target, error).permissions();
  std::filesystem::permissions(target, mode, error);
  return {.path = target, .original = original};
}

void restore(const SavedPermissions& saved)
{
  auto error = std::error_code{};
  std::filesystem::permissions(saved.path, saved.original, error);
}

bool readable(const std::filesystem::path& path)
{
  if (std::filesystem::is_directory(path)) {
    auto error = std::error_code{};
    static_cast<void>(std::filesystem::directory_iterator{path, error});
    return !error;
  }
  return std::ifstream{path}.is_open();
}
}

struct ReadLock::Impl
{
  SavedPermissions saved;
};

ReadLock::ReadLock(const std::filesystem::path& path)
    : impl_{std::make_unique<Impl>(
          Impl{.saved = restrictTo(path, std::filesystem::perms::none)})}
{
}

ReadLock::~ReadLock()
{
  restore(impl_->saved);
}

bool ReadLock::enforced() const
{
  return !readable(impl_->saved.path);
}

struct StatLock::Impl
{
  SavedPermissions saved;
  std::filesystem::path file;
};

StatLock::StatLock(const std::filesystem::path& path)
    : impl_{std::make_unique<Impl>(
          Impl{.saved = restrictTo(path.parent_path(),
                                   std::filesystem::perms::owner_read),
               .file = path})}
{
}

StatLock::~StatLock()
{
  restore(impl_->saved);
}

bool StatLock::enforced() const
{
  auto error = std::error_code{};
  static_cast<void>(std::filesystem::status(impl_->file, error));
  return static_cast<bool>(error);
}
}
