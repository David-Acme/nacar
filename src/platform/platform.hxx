#pragma once

#include "platform/events.hxx"
#include "platform/window.hxx"

#include <chrono>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <string>
#include <string_view>
#include <vector>

namespace nacar::platform
{
struct PlatformState;

struct PlatformDesc
{
  std::string videoDriver;
};

class Platform
{
public:
  static Result<Platform> start(const PlatformDesc& desc);

  Platform(const Platform&) = delete;
  Platform& operator=(const Platform&) = delete;
  Platform(Platform&& other) noexcept;
  Platform& operator=(Platform&& other) noexcept;
  ~Platform();

  Result<WindowId> createWindow(const WindowDesc& desc);
  Result<void> destroyWindow(WindowId id);
  Result<WindowMetrics> windowMetrics(WindowId id) const;
  Result<void> setTitle(WindowId id, std::string_view title);

  Result<void> pollEvents(std::vector<Event>& out);
  Result<void> waitEvents(std::vector<Event>& out,
                          std::chrono::milliseconds timeout);
  Result<std::uint64_t> skippedEventCount() const;

  Result<std::string> clipboardText() const;
  Result<void> setClipboardText(std::string_view text);

private:
  explicit Platform(std::unique_ptr<PlatformState> state);
  Result<void> shutdown();

  std::unique_ptr<PlatformState> state_;
};
}
