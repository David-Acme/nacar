#include "cli/cli-errors.hxx"
#include "cli/project-files.hxx"

#include <windows.h>

#include <errhandlingapi.h>
#include <fileapi.h>
#include <filesystem>
#include <handleapi.h>
#include <minwindef.h>
#include <nacar/base/error/result.hxx>
#include <string>
#include <system_error>
#include <winbase.h>
#include <winerror.h>
#include <winnt.h>

namespace nacar::cli
{
namespace
{
class FileHandle
{
public:
  explicit FileHandle(HANDLE handle) : handle_{handle} {}
  ~FileHandle()
  {
    if (handle_ != INVALID_HANDLE_VALUE) {
      CloseHandle(handle_);
    }
  }
  FileHandle(const FileHandle&) = delete;
  FileHandle& operator=(const FileHandle&) = delete;
  FileHandle(FileHandle&&) = delete;
  FileHandle& operator=(FileHandle&&) = delete;

  HANDLE get() const { return handle_; }

private:
  HANDLE handle_;
};

std::string systemMessage(DWORD code)
{
  return std::system_category().message(static_cast<int>(code));
}
}

Result<void> checkRegularFile(const std::filesystem::path& path)
{
  const auto file = FileHandle{
      CreateFileW(path.c_str(), 0,
                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                  nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr)};
  if (file.get() == INVALID_HANDLE_VALUE) {
    const auto code = GetLastError();
    if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND) {
      return fail(cli_errors::MISSING_FILE, path.string());
    }
    if (code == ERROR_PIPE_BUSY) {
      return fail(cli_errors::NOT_REGULAR_FILE, path.string());
    }
    return fail(cli_errors::UNREADABLE_FILE,
                path.string() + ": " + systemMessage(code));
  }
  SetLastError(ERROR_SUCCESS);
  const auto type = GetFileType(file.get());
  if (type == FILE_TYPE_UNKNOWN && GetLastError() != ERROR_SUCCESS) {
    return fail(cli_errors::UNREADABLE_FILE,
                path.string() + ": " + systemMessage(GetLastError()));
  }
  if (type != FILE_TYPE_DISK) {
    return fail(cli_errors::NOT_REGULAR_FILE, path.string());
  }
  auto information = BY_HANDLE_FILE_INFORMATION{};
  if (!GetFileInformationByHandle(file.get(), &information)) {
    return fail(cli_errors::UNREADABLE_FILE,
                path.string() + ": " + systemMessage(GetLastError()));
  }
  if ((information.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
    return fail(cli_errors::NOT_REGULAR_FILE, path.string());
  }
  return {};
}
}
