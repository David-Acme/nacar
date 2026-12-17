#pragma once

#include <filesystem>
#include <memory>

namespace nacar::test_support
{
class ReadLock
{
public:
  explicit ReadLock(const std::filesystem::path& path);
  ~ReadLock();
  ReadLock(const ReadLock&) = delete;
  ReadLock& operator=(const ReadLock&) = delete;
  ReadLock(ReadLock&&) = delete;
  ReadLock& operator=(ReadLock&&) = delete;

  bool enforced() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

class StatLock
{
public:
  explicit StatLock(const std::filesystem::path& path);
  ~StatLock();
  StatLock(const StatLock&) = delete;
  StatLock& operator=(const StatLock&) = delete;
  StatLock(StatLock&&) = delete;
  StatLock& operator=(StatLock&&) = delete;

  bool enforced() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}
