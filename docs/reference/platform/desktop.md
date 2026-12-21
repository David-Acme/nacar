# nacar::platform on desktop

Module `platform`: `src/platform/` (private headers, `platform.hxx`,
`window.hxx`, `events.hxx`, `platform-state.hxx`, `platform-errors.hxx`).
It is built only when `NACAR_PLATFORM` is `linux`, `windows` or `macos`, and it
depends on `nacar::base-error`, `nacar::base-text` and SDL3. Android and iOS do
not build it; their hosts own their windows and input.

## Start and stop

`Platform::start(PlatformDesc{.videoDriver})` returns `Result<Platform>`.

- It starts only the SDL video and events subsystems.
- A non-empty `videoDriver` is forced with `SDL_HINT_OVERRIDE`, so an
  environment variable such as `SDL_VIDEODRIVER` cannot change it. After
  `SDL_Init`, the active driver must equal the requested name, or start fails
  with `platform.driver-mismatch`. An empty name uses SDL's own choice, which
  honours the environment. If that fails and no `SDL_VIDEODRIVER` is set, start
  fails with `platform.no-display`, because no display server was reachable and
  no driver was named. With the variable set, the failure is
  `platform.init-failed`.
- A second start while one platform is alive fails with
  `platform.already-started`. The check is SDL's own video state, so any code
  that started SDL video in the process counts too.
- `Platform` is move-only. A moved-from object answers every call with
  `platform.not-started`.
- Destroying the platform destroys its windows and quits the subsystems it
  started.

Thread rule: every call on a platform must come from the thread that called
`start`. The check runs in every build. A call from another thread returns
`platform.wrong-thread` without touching SDL, and the platform stays usable on
its own thread. Destroying the platform or move-assigning over it from another
thread also skips SDL: the platform's own memory is freed, but SDL stays
initialized and its windows stay open, and a later `start` fails with
`platform.already-started`. SDL is never called off its thread; this leak is
accepted.

## Windows

- `createWindow(WindowDesc{title, width, height, resizable, hidden})` returns a
  `WindowId` made of a slot index and a generation. Width and height must be
  whole numbers from 1 to 16384 (`platform.invalid-window-size`). The title must
  be UTF-8 without NUL bytes (`platform.invalid-text`).
- Windows are created with `SDL_WINDOW_HIGH_PIXEL_DENSITY`.
- `destroyWindow`, `windowMetrics` and `setTitle` take an id. An id whose slot
  is free or reused, or that was never issued, fails with
  `platform.unknown-window`. A reused slot gets a new generation, so the old id
  stays stale.
- `windowMetrics` returns the logical size, the pixel size from SDL, and
  `displayScale` from `SDL_GetWindowDisplayScale`.

## Events

`pollEvents(out)` appends every translated event in the queue to `out`.
`waitEvents(out, timeout)` blocks up to `timeout` with `SDL_WaitEventTimeout`,
then drains the rest of the queue. A negative timeout fails with
`platform.invalid-timeout`. A timeout above `INT_MAX` milliseconds is capped.
`waitEvents(out)` has no timeout and blocks with `SDL_WaitEvent` until an event
arrives. If SDL reports an error, it fails with `platform.wait-failed`.

`Event` is a `std::variant` of these structs:

| Struct | Produced by | Payload |
|---|---|---|
| `QuitRequested` | `SDL_EVENT_QUIT` | none |
| `WindowCloseRequested` | `SDL_EVENT_WINDOW_CLOSE_REQUESTED` | window |
| `WindowShown` | `SDL_EVENT_WINDOW_SHOWN` | window |
| `WindowResized` | `SDL_EVENT_WINDOW_RESIZED`, `SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED` | window, metrics |
| `WindowScaleChanged` | `SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED` | window, metrics |
| `WindowExposed` | `SDL_EVENT_WINDOW_EXPOSED` | window |
| `WakeRequested` | the user event type that `Waker::wake()` pushes | none |
| `PointerMoved` | `SDL_EVENT_MOUSE_MOTION` | window, x, y |
| `PointerPressed`, `PointerReleased` | mouse button down and up | window, x, y, button |
| `PointerWheel` | `SDL_EVENT_MOUSE_WHEEL` | window, x, y, deltaX, deltaY |
| `KeyPressed`, `KeyReleased` | key down and up | window, key, modifiers, and for presses `repeat` |
| `TextInput` | `SDL_EVENT_TEXT_INPUT` | window, UTF-8 text |

Coordinates are SDL's window-relative logical coordinates, as doubles.
Buttons are `left`, `middle`, `right`, `extra1` and `extra2`; any other button
is `unknown`. Keys are the `Key` enum: letters `a` to `z`, digits `digit0` to
`digit9`, `enter`, `escape`, `backspace`, `deleteKey`, `tab`, `space`, the
arrows, `home`, `end`, `pageUp`, `pageDown`, `insert`, and the modifier keys
`shift`, `control`, `alt` and `meta`. A key outside this list is `unknown`, and
its event is still sent. Modifiers are four flags, and left and right keys
set the same flag.

An SDL event that is not translated (IME composition, clipboard updates, user
events, events for a window the platform does not own) is skipped.
`skippedEventCount()` counts them. An event for a destroyed window is also
skipped and counted. A text-input event with a null text pointer, or with text
that is not valid UTF-8, is skipped and counted too, so every `TextInput`
holds valid UTF-8.

## Waking and presenting

`Platform::waker()` returns a `Waker`. It holds only the user event type that
`start()` registers with `SDL_RegisterEvents`. `Waker::wake()` pushes that event
with `SDL_PushEvent`, which SDL documents as thread-safe, so any thread may call
it. The event is reported as `WakeRequested`. A failed push fails with
`platform.wake-failed`. If the event type could not be registered, `waker()`
fails with `platform.wake-unavailable`.

`Platform::present(PresentDesc)` takes a window, a `PixelView`: premultiplied
RGBA8 bytes, a width, a height and a row stride in bytes, and the rectangles.
For each rectangle in `rects` it converts the pixels into the window surface
format with `SDL_ConvertPixels`, then calls `SDL_UpdateWindowSurfaceRects` once.
Pixels outside the rectangles are not touched. Alpha is dropped, so the frame
composites over black. The view must be well formed
(`platform.invalid-pixel-view`), its size must equal the surface size
(`platform.surface-mismatch`), and every rectangle must lie inside the surface
(`platform.invalid-present-rect`). The surface is fetched with
`SDL_GetWindowSurface` on every call, because SDL invalidates it on resize.
`present` is main-thread only, as are the SDL window surface calls it makes.
`Waker` is the only platform object the render thread may use.

## Clipboard

`clipboardText()` and `setClipboardText(text)` use the system clipboard of the
active driver. The `dummy` and `offscreen` drivers keep the clipboard inside
the process, so on them both calls fail with `platform.clipboard-unavailable`
rather than returning empty text. `setClipboardText` checks the UTF-8 and NUL
rules first, so invalid text fails with `platform.invalid-text` on any driver.

## Errors

| Code | Meaning |
|---|---|
| `platform.already-started` | video is already started |
| `platform.not-started` | the platform is moved from or not started |
| `platform.wrong-thread` | the call or destruction came from a thread other than the one that started the platform |
| `platform.init-failed` | SDL could not start video and events; the detail has SDL's text |
| `platform.no-display` | no driver was named, no `SDL_VIDEODRIVER` is set, and SDL found no reachable display; the detail has SDL's text |
| `platform.driver-mismatch` | SDL started another driver than the one requested |
| `platform.invalid-window-size` | width or height is not a whole number from 1 to 16384 |
| `platform.invalid-text` | title or clipboard text is not UTF-8, or has a NUL |
| `platform.invalid-timeout` | negative wait timeout |
| `platform.unknown-window` | the window id is stale, reused or never issued |
| `platform.window-create-failed` | `SDL_CreateWindow` failed |
| `platform.window-failed` | an SDL window query or update failed |
| `platform.clipboard-unavailable` | the active driver has no system clipboard |
| `platform.clipboard-failed` | SDL failed to read or set the clipboard |

## Build and dependency

`conanfile.py` adds `sdl/3.4.22` (zlib licence,
https://www.libsdl.org, recipe in `conan/recipes/recipes/sdl`) on `Linux`, `Windows` and `Macos`. Its options are
reduced to the video subsystem: audio, camera, GPU, render, joystick, haptic,
HID, power, sensor, dialogs, tray, OpenGL, OpenGL ES and Vulkan are off, plus
DirectX on Windows, Metal on macOS, and on Linux Wayland, D-Bus and libudev.
X11 stays on, so a Linux build has the `x11` video driver.

On Linux, `xorg/system` is the only package the change adds to the host graph
(`conan graph info`, recorded in `licenses/conan-graph.txt`). It needs the
X.Org development packages, which the CI jobs and the distribution images
install. Its licence record and notice are in `licenses/third-party.txt` and
`docs/THIRD-PARTY-NOTICES.md`.

SDL loads X11 at run time with `dlopen` (`SDL_X11_SHARED`): `libX11.so.6`,
`libXcursor.so.1`, `libXext.so.6`, `libXfixes.so.3`, `libXi.so.6`,
`libXrandr.so.2`, `libXss.so.1` and `libXtst.so.6`. nacar does not redistribute
these libraries; the user's system provides them. SDL's X11 build compiles in the
X.Org headers listed under `## xorg` in `docs/THIRD-PARTY-NOTICES.md`, whose
complete COPYING notices are quoted there. The linker would still record X11 as
`DT_NEEDED`, so `src/platform/CMakeLists.txt` passes
`--as-needed` on Linux, and the platform binaries then carry no X11 library
entries. `libnacar.so` does not link the platform module at all.

Release sizes, stripped, x86_64 Linux, with the same toolchain. "Before" is the
base commit `55a27e4` built on its own:

| Binary | Before | After |
|---|---|---|
| `libnacar.so` | 14,232 bytes | 14,232 bytes |
| `nacar-test-platform` | 3,318,768 bytes | 3,531,984 bytes |
| `nacar-test-platform-window` | not built | 2,401,296 bytes |
| `nacar-test-platform-no-display` | not built | 3,339,440 bytes |

Peak RSS of each test run, with `DISPLAY`, `WAYLAND_DISPLAY` and
`SDL_VIDEODRIVER` unset: 13,848 KB before for `nacar-test-platform` (base
commit), and for the release builds 13,892 KB for `nacar-test-platform` and
13,956 KB for `nacar-test-platform-no-display`.

## Not built yet

- Native Wayland. The `sdl` recipe would link `libwayland-client` and
  `libdecor` statically. With `wayland` on, the host graph also pulls cairo
  (LGPL-2.1 or MPL-1.1), pango, glib, dbus (AFL or GPL) and more, which the
  licence gate rejects, so Wayland stays off. The planned path, for a later
  task: a local recipe variant of `sdl` in the repository's local recipes index,
  with `SDL_WAYLAND_SHARED` and `SDL_WAYLAND_LIBDECOR_SHARED` on, so that
  `libwayland-client` and `libdecor` are loaded with `dlopen`. Known limit: under
  XWayland, fractional scaling is blurry.

## Not in this module

GPU presentation, rendering, IME composition, tray, dialogs, drag and drop,
cursors, multi-monitor enumeration, and Android or iOS hosts.

## Tests

`tests/unit/platform-*-test.cc` (target `nacar-test-platform`) use only the
`offscreen` and `dummy` drivers and never open a window on a desktop. The
thread rule is tested from a second thread, including the destructor path.

`tests/unit/platform-no-display-test.cc` (Linux only; target
`nacar-test-platform-no-display`, ctest `platform-no-display`) runs with
`DISPLAY`, `WAYLAND_DISPLAY` and `SDL_VIDEODRIVER` unset. The CTest executor is
a wrapper that unsets them, set by `nacar_unit_test(... NO_DISPLAY)`. The test
environment also names `SDL_VIDEODRIVER=nacar-missing-driver`, so a run without
the wrapper fails in every environment, CI included. The wrapper passes the
test time zone on. The test checks that a start with no driver name and no
display fails with `platform.no-display`, and that the failed start leaves no
SDL video or events subsystem running.

`platform-linkage-no-x11-wayland-glib` (Linux only; `tests/cmake`) runs
`cmake/nacar-check-linkage.cmake` with the `readelf` that CMake finds. It reads
the `DT_NEEDED` entries of the three platform binaries and fails on any X11,
Wayland, decor, D-Bus, GLib, GObject or GIO library, because SDL loads them with
`dlopen`.

`tests/display/platform-window-smoke.cc` (target `nacar-test-platform-window`,
ctest `display-platform-window-smoke`) opens one 320 by 320 window with the
empty driver and checks its logical and pixel size. It exits with code 77, which
CTest reports as skipped, unless `NACAR_DISPLAY_TESTS` is `1`. The `display-smoke`
CI job runs it under Xvfb with `SDL_VIDEODRIVER=x11`. Local runs must not set
`NACAR_DISPLAY_TESTS`. The test waits for the `WindowShown` event of its window
and fails if none arrives within 5 seconds, then checks the window size.

`tests/unit/platform-wake-test.cc` checks that a waker used from another thread
unblocks an untimed `waitEvents`. `tests/unit/platform-present-test.cc` checks
that `present` changes only the given rectangles and converts the pixels. Both
use the offscreen driver and need no display.
