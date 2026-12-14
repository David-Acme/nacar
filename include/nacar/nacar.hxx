#pragma once

#include <cstdint>
#include <memory>
#include <nacar/abi-errors.hxx>
#include <nacar/base/error/result.hxx>
#include <nacar/nacar.h>
#include <string>
#include <string_view>

namespace nacar
{
struct AppDesc
{
  std::string_view id;
};

struct Version
{
  std::uint32_t major = 0;
  std::uint32_t minor = 0;
  std::uint32_t patch = 0;

  friend bool operator==(const Version&, const Version&) = default;
};

namespace detail
{
inline const ErrorDefinition* abiDefinition(std::string_view code)
{
  if (code == abi_errors::NULL_ARGUMENT.code) {
    return &abi_errors::NULL_ARGUMENT;
  }
  if (code == abi_errors::STRUCT_TOO_SMALL.code) {
    return &abi_errors::STRUCT_TOO_SMALL;
  }
  if (code == abi_errors::INVALID_APP_ID.code) {
    return &abi_errors::INVALID_APP_ID;
  }
  return nullptr;
}

inline Error toError(const nacar_result& result)
{
  const auto code =
      std::string_view{result.error_code.data, result.error_code.size};
  if (const auto* definition = abiDefinition(code); definition != nullptr) {
    return Error{.definition = definition, .detail = {}, .fields = {}};
  }
  const auto message =
      std::string_view{result.error_message.data, result.error_message.size};
  return Error{.definition = &abi_errors::UNKNOWN_ERROR,
               .detail = std::string{code} + ": " + std::string{message},
               .fields = {}};
}
}

inline Version version()
{
  const auto raw = nacar_version_get();
  return Version{.major = raw.major, .minor = raw.minor, .patch = raw.patch};
}

class App
{
public:
  App(App&& other) noexcept = default;
  App& operator=(App&& other) noexcept = default;
  App(const App&) = delete;
  App& operator=(const App&) = delete;
  ~App() = default;

  static Result<App> create(const AppDesc& desc);
  std::string_view id() const;

private:
  struct Destroy
  {
    void operator()(nacar_app* handle) const noexcept
    {
      nacar_app_destroy(handle);
    }
  };

  explicit App(nacar_app* handle) : handle_{handle} {}

  std::unique_ptr<nacar_app, Destroy> handle_;
};

inline Result<App> App::create(const AppDesc& desc)
{
  const auto raw = nacar_app_desc{.struct_size = static_cast<std::uint32_t>(
                                      sizeof(nacar_app_desc)),
                                  .id = nacar_str{.data = desc.id.data(),
                                                  .size = desc.id.size()}};
  nacar_app* handle = nullptr;
  const auto result = nacar_app_create(&raw, &handle);
  if (result.ok == 0) {
    return tl::unexpected<Error>{detail::toError(result)};
  }
  return App{handle};
}

inline std::string_view App::id() const
{
  const auto text = nacar_app_id(handle_.get());
  return std::string_view{text.data, text.size};
}
}
