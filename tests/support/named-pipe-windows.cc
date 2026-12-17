#include "named-pipe.hxx"

#include <windows.h>

#include <fileapi.h>
#include <filesystem>
#include <handleapi.h>
#include <memory>
#include <minwindef.h>
#include <namedpipeapi.h>
#include <random>
#include <string>
#include <winbase.h>
#include <winnt.h>

namespace nacar::test_support
{
namespace
{
constexpr DWORD BUFFER_BYTES = 512;
constexpr DWORD ONE_INSTANCE = 1;

std::filesystem::path uniquePipeName()
{
  return std::filesystem::path{L"\\\\.\\pipe\\nacar-test-" +
                               std::to_wstring(std::random_device{}())};
}
}

struct PipeServer::Impl
{
  std::filesystem::path name;
  HANDLE server = INVALID_HANDLE_VALUE;
  HANDLE client = INVALID_HANDLE_VALUE;
  bool valid = false;
};

PipeServer::PipeServer(PipeState state) : impl_{std::make_unique<Impl>()}
{
  impl_->name = uniquePipeName();
  const auto instances =
      state == PipeState::busy ? ONE_INSTANCE : PIPE_UNLIMITED_INSTANCES;
  impl_->server = CreateNamedPipeW(impl_->name.c_str(), PIPE_ACCESS_DUPLEX,
                                   PIPE_TYPE_BYTE | PIPE_WAIT, instances,
                                   BUFFER_BYTES, BUFFER_BYTES, 0, nullptr);
  impl_->valid = impl_->server != INVALID_HANDLE_VALUE;
  if (state == PipeState::busy && impl_->valid) {
    impl_->client =
        CreateFileW(impl_->name.c_str(), GENERIC_READ | GENERIC_WRITE, 0,
                    nullptr, OPEN_EXISTING, 0, nullptr);
    impl_->valid = impl_->client != INVALID_HANDLE_VALUE;
  }
}

PipeServer::~PipeServer()
{
  if (impl_->client != INVALID_HANDLE_VALUE) {
    CloseHandle(impl_->client);
  }
  if (impl_->server != INVALID_HANDLE_VALUE) {
    CloseHandle(impl_->server);
  }
}

bool PipeServer::valid() const
{
  return impl_->valid;
}

const std::filesystem::path& PipeServer::name() const
{
  return impl_->name;
}
}
