#pragma once

#include "platform/events.hxx"
#include "platform/window.hxx"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <nacar/base/error/result.hxx>
#include <span>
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

struct PixelView
{
  std::span<const std::byte> pixels;
  std::int32_t width = 0;
  std::int32_t height = 0;
  std::size_t stride = 0;
};

struct PixelRect
{
  std::int32_t x = 0;
  std::int32_t y = 0;
  std::int32_t width = 0;
  std::int32_t height = 0;

  friend bool operator==(const PixelRect&, const PixelRect&) = default;
};

struct PresentDesc
{
  WindowId window;
  PixelView view;
  std::span<const PixelRect> rects;
};

class Waker
{
public:
  Result<void> wake() const;

private:
  friend class Platform;
  explicit Waker(std::uint32_t eventType);

  std::uint32_t eventType_ = 0;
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
  Result<void> waitEvents(std::vector<Event>& out);
  Result<void> waitEvents(std::vector<Event>& out,
                          std::chrono::milliseconds timeout);
  Result<std::uint64_t> skippedEventCount() const;
  Result<Waker> waker() const;
  Result<void> present(PresentDesc desc);

  Result<std::string> clipboardText() const;
  Result<void> setClipboardText(std::string_view text);

private:
  explicit Platform(std::unique_ptr<PlatformState> state);
  Result<void> shutdown();

  std::unique_ptr<PlatformState> state_;
};
}
