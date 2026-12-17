#pragma once

#include "text/fonts/fonts-errors.hxx"

#include <windows.h>

#include <memory>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>

namespace nacar::text::fonts::dwrite
{
template <typename Interface>
struct ComRelease
{
  void operator()(Interface* object) const { object->Release(); }
};

template <typename Interface>
using ComPtr = std::unique_ptr<Interface, ComRelease<Interface>>;

template <typename Interface>
ComPtr<Interface> adopt(Interface* object)
{
  return ComPtr<Interface>{object};
}

inline Result<void> checked(HRESULT hr, std::string_view call)
{
  if (SUCCEEDED(hr)) {
    return {};
  }
  return fail(text_errors::LOOKUP_FAILED,
              std::string{call} + " failed with HRESULT " + std::to_string(hr));
}
}
