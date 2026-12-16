#pragma once

#include "base/locale/locale-icu.hxx"

#include <cstdint>
#include <memory>
#include <string_view>

namespace nacar::test
{
enum class FakeIcuFault : std::uint8_t
{
  none,
  fail,
  overflow
};

struct FakeIcuPlan
{
  std::string_view symbol;
  std::int32_t call = 0;
  FakeIcuFault fault = FakeIcuFault::none;
};

void armFakeIcu(const FakeIcuPlan& plan);
icu::SymbolResolver fakeIcuResolver(std::string_view missing);
std::unique_ptr<icu::LibraryHandles> fakeIcuHandles();
std::string_view lastNumberLocale();
}
