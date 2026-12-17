#include "junction.hxx"

#include <windows.h>

#include <cstddef>
#include <cstring>
#include <errhandlingapi.h>
#include <fileapi.h>
#include <filesystem>
#include <handleapi.h>
#include <ioapiset.h>
#include <minwindef.h>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
#include <winbase.h>
#include <winioctl.h>
#include <winnt.h>

namespace nacar::test_support
{
namespace
{
constexpr std::wstring_view NT_PREFIX = L"\\??\\";
constexpr std::size_t COMMON_HEADER_BYTES = 8;

struct MountPointHeader
{
  DWORD ReparseTag;
  WORD ReparseDataLength;
  WORD Reserved;
  WORD SubstituteNameOffset;
  WORD SubstituteNameLength;
  WORD PrintNameOffset;
  WORD PrintNameLength;
};
static_assert(sizeof(MountPointHeader) == 16);

std::string systemMessage(DWORD code)
{
  return std::system_category().message(static_cast<int>(code));
}

std::string makeMountPoint(const std::filesystem::path& link,
                           const std::filesystem::path& target)
{
  if (!CreateDirectoryW(link.c_str(), nullptr)) {
    return "CreateDirectoryW: " + systemMessage(GetLastError());
  }
  const auto handle =
      CreateFileW(link.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                  FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                  nullptr);
  if (handle == INVALID_HANDLE_VALUE) {
    return "CreateFileW: " + systemMessage(GetLastError());
  }
  const auto absolute = std::filesystem::absolute(target).wstring();
  const auto substitute = std::wstring{NT_PREFIX} + absolute;
  const auto substituteBytes = substitute.size() * sizeof(wchar_t);
  const auto printBytes = absolute.size() * sizeof(wchar_t);
  const auto total = sizeof(MountPointHeader) + substituteBytes +
                     sizeof(wchar_t) + printBytes + sizeof(wchar_t);
  auto buffer = std::vector<unsigned char>(total);
  const auto header = MountPointHeader{
      .ReparseTag = IO_REPARSE_TAG_MOUNT_POINT,
      .ReparseDataLength = static_cast<WORD>(total - COMMON_HEADER_BYTES),
      .Reserved = 0,
      .SubstituteNameOffset = 0,
      .SubstituteNameLength = static_cast<WORD>(substituteBytes),
      .PrintNameOffset = static_cast<WORD>(substituteBytes + sizeof(wchar_t)),
      .PrintNameLength = static_cast<WORD>(printBytes),
  };
  std::memcpy(buffer.data(), &header, sizeof(header));
  std::memcpy(buffer.data() + sizeof(header), substitute.c_str(),
              substituteBytes + sizeof(wchar_t));
  std::memcpy(buffer.data() + sizeof(header) + substituteBytes +
                  sizeof(wchar_t),
              absolute.c_str(), printBytes + sizeof(wchar_t));
  auto returned = DWORD{0};
  const auto set =
      DeviceIoControl(handle, FSCTL_SET_REPARSE_POINT, buffer.data(),
                      static_cast<DWORD>(buffer.size()), nullptr, 0, &returned,
                      nullptr);
  const auto code = GetLastError();
  CloseHandle(handle);
  if (!set) {
    return "FSCTL_SET_REPARSE_POINT: " + systemMessage(code);
  }
  return {};
}
}

Junction::Junction(const std::filesystem::path& link,
                   const std::filesystem::path& target)
    : link_{link}, error_{makeMountPoint(link, target)}
{
}

Junction::~Junction()
{
  if (error_.empty()) {
    RemoveDirectoryW(link_.c_str());
  }
}

const std::string& Junction::error() const
{
  return error_;
}
}
