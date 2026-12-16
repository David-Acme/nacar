#include "platform-move.hxx"
#include "platform/platform-errors.hxx"
#include "platform/platform.hxx"

#include <catch2/catch_test_macros.hpp>
#include <nacar/base/error/error-definition.hxx>
#include <string>
#include <utility>

namespace
{
using nacar::platform::Platform;
using nacar::platform::PlatformDesc;
namespace platform_errors = nacar::platform_errors;
using nacar::platform::test::moveOutOf;

Platform startWith(const char* driver)
{
  auto started = Platform::start(PlatformDesc{.videoDriver = driver});
  REQUIRE(started.has_value());
  return std::move(started.value());
}
}

TEST_CASE(
    "the offscreen driver reports the clipboard as unavailable, not as empty")
{
  auto platform = startWith("offscreen");

  const auto text = platform.clipboardText();

  REQUIRE_FALSE(text.has_value());
  CHECK(nacar::is(text.error(), platform_errors::CLIPBOARD_UNAVAILABLE));
}

TEST_CASE("the dummy driver reports the clipboard as unavailable")
{
  auto platform = startWith("dummy");

  const auto text = platform.clipboardText();
  const auto set = platform.setClipboardText("copied");

  REQUIRE_FALSE(text.has_value());
  CHECK(nacar::is(text.error(), platform_errors::CLIPBOARD_UNAVAILABLE));
  REQUIRE_FALSE(set.has_value());
  CHECK(nacar::is(set.error(), platform_errors::CLIPBOARD_UNAVAILABLE));
}

TEST_CASE(
    "setClipboardText rejects text that is not UTF-8 before the driver check")
{
  auto platform = startWith("offscreen");

  const auto badUtf8 = platform.setClipboardText("\xFF");
  const auto withNul = platform.setClipboardText(std::string{"a\0b", 3});

  REQUIRE_FALSE(badUtf8.has_value());
  CHECK(nacar::is(badUtf8.error(), platform_errors::INVALID_TEXT));
  REQUIRE_FALSE(withNul.has_value());
  CHECK(nacar::is(withNul.error(), platform_errors::INVALID_TEXT));
}

TEST_CASE("clipboard calls on an unstarted platform are an error")
{
  auto source = startWith("offscreen");
  const auto target = moveOutOf(source);

  const auto text = source.clipboardText();
  const auto set = source.setClipboardText("x");

  REQUIRE_FALSE(text.has_value());
  CHECK(nacar::is(text.error(), platform_errors::NOT_STARTED));
  REQUIRE_FALSE(set.has_value());
  CHECK(nacar::is(set.error(), platform_errors::NOT_STARTED));
}
