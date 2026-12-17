#include "path-lock.hxx"

#include <windows.h>

#include <accctrl.h>
#include <aclapi.h>
#include <array>
#include <cstddef>
#include <fileapi.h>
#include <filesystem>
#include <handleapi.h>
#include <memory>
#include <minwindef.h>
#include <securitybaseapi.h>
#include <string>
#include <winbase.h>
#include <winnt.h>

namespace nacar::test_support
{
struct ReadLock::Impl
{
  HANDLE handle;
};

ReadLock::ReadLock(const std::filesystem::path& path)
    : impl_{std::make_unique<Impl>(
          Impl{.handle = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr,
                                     OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS,
                                     nullptr)})}
{
}

ReadLock::~ReadLock()
{
  if (impl_->handle != INVALID_HANDLE_VALUE) {
    CloseHandle(impl_->handle);
  }
}

bool ReadLock::enforced() const
{
  return true;
}

struct StatLock::Impl
{
  std::wstring name;
  PSECURITY_DESCRIPTOR descriptor = nullptr;
  PACL original = nullptr;
  PACL locked = nullptr;
};

StatLock::StatLock(const std::filesystem::path& path)
    : impl_{std::make_unique<Impl>()}
{
  impl_->name = path.wstring();
  GetNamedSecurityInfoW(impl_->name.data(), SE_FILE_OBJECT,
                        DACL_SECURITY_INFORMATION, nullptr, nullptr,
                        &impl_->original, nullptr, &impl_->descriptor);
  auto everyone = std::array<std::byte, SECURITY_MAX_SID_SIZE>{};
  auto everyoneSize = static_cast<DWORD>(everyone.size());
  CreateWellKnownSid(WinWorldSid, nullptr, everyone.data(), &everyoneSize);
  auto denial = EXPLICIT_ACCESS_W{};
  denial.grfAccessPermissions = FILE_READ_DATA | FILE_READ_ATTRIBUTES;
  denial.grfAccessMode = DENY_ACCESS;
  denial.grfInheritance = NO_INHERITANCE;
  BuildTrusteeWithSidW(&denial.Trustee, everyone.data());
  SetEntriesInAclW(1, &denial, impl_->original, &impl_->locked);
  SetNamedSecurityInfoW(impl_->name.data(), SE_FILE_OBJECT,
                        DACL_SECURITY_INFORMATION, nullptr, nullptr,
                        impl_->locked, nullptr);
}

StatLock::~StatLock()
{
  if (impl_->descriptor != nullptr) {
    SetNamedSecurityInfoW(impl_->name.data(), SE_FILE_OBJECT,
                          DACL_SECURITY_INFORMATION, nullptr, nullptr,
                          impl_->original, nullptr);
  }
  LocalFree(impl_->locked);
  LocalFree(impl_->descriptor);
}

bool StatLock::enforced() const
{
  return true;
}
}
