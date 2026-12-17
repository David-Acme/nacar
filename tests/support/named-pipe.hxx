#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>

namespace nacar::test_support
{
enum class PipeState : std::uint8_t
{
  available,
  busy
};

class PipeServer
{
public:
  explicit PipeServer(PipeState state);
  ~PipeServer();
  PipeServer(const PipeServer&) = delete;
  PipeServer& operator=(const PipeServer&) = delete;
  PipeServer(PipeServer&&) = delete;
  PipeServer& operator=(PipeServer&&) = delete;

  bool valid() const;
  const std::filesystem::path& name() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}
