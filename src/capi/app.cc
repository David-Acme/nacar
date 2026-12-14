#include <memory>
#include <nacar/abi-errors.hxx>
#include <nacar/base/error/error-definition.hxx>
#include <nacar/nacar.h>
#include <string>
#include <string_view>

struct nacar_app
{
  std::string id;
};

namespace
{
nacar_str textOf(std::string_view text)
{
  return nacar_str{.data = text.data(), .size = text.size()};
}

nacar_result successResult()
{
  return nacar_result{.ok = 1,
                      .error_code = textOf(""),
                      .error_message = textOf("")};
}

nacar_result failureResult(const nacar::ErrorDefinition& definition)
{
  return nacar_result{.ok = 0,
                      .error_code = textOf(definition.code),
                      .error_message = textOf(definition.message)};
}

bool isLower(char value)
{
  return value >= 'a' && value <= 'z';
}

bool isDigit(char value)
{
  return value >= '0' && value <= '9';
}

bool isSegment(std::string_view segment, bool hyphenAllowed)
{
  if (segment.empty() || !isLower(segment.front())) {
    return false;
  }
  for (const auto value : segment.substr(1)) {
    const auto allowed =
        isLower(value) || isDigit(value) || (hyphenAllowed && value == '-');
    if (!allowed) {
      return false;
    }
  }
  return true;
}

bool isAppId(std::string_view id)
{
  const auto firstDot = id.find('.');
  if (firstDot == std::string_view::npos ||
      !isSegment(id.substr(0, firstDot), false)) {
    return false;
  }
  auto rest = id.substr(firstDot + 1);
  while (true) {
    const auto dot = rest.find('.');
    if (!isSegment(rest.substr(0, dot), true)) {
      return false;
    }
    if (dot == std::string_view::npos) {
      return true;
    }
    rest.remove_prefix(dot + 1);
  }
}
}

nacar_result nacar_app_create(const nacar_app_desc* desc, nacar_app** out_app)
{
  if (out_app == nullptr) {
    return failureResult(nacar::abi_errors::NULL_ARGUMENT);
  }
  *out_app = nullptr;
  if (desc == nullptr) {
    return failureResult(nacar::abi_errors::NULL_ARGUMENT);
  }
  if (desc->struct_size < sizeof(nacar_app_desc)) {
    return failureResult(nacar::abi_errors::STRUCT_TOO_SMALL);
  }
  if (desc->id.data == nullptr && desc->id.size != 0) {
    return failureResult(nacar::abi_errors::NULL_ARGUMENT);
  }
  const auto id = std::string_view{desc->id.data, desc->id.size};
  if (!isAppId(id)) {
    return failureResult(nacar::abi_errors::INVALID_APP_ID);
  }
  auto app = std::make_unique<nacar_app>();
  app->id = std::string{id};
  *out_app = app.release();
  return successResult();
}

void nacar_app_destroy(nacar_app* app)
{
  const auto owned = std::unique_ptr<nacar_app>{app};
}

nacar_str nacar_app_id(const nacar_app* app)
{
  if (app == nullptr) {
    return textOf("");
  }
  return textOf(app->id);
}
