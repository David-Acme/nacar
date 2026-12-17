# nacar::app frame loop

`FrameLoop` (`src/app/frame-loop.hxx`) drives one window. The UI thread owns
the scene and builds the display list. It packs an immutable frame packet into
`FrameArenas` memory and hands it to a render thread. The render thread
rasterises the damaged regions into one of two CPU targets. The UI thread then
presents only the damaged rectangles, through `Platform::present`.

## Threads and ownership

- The UI thread calls `FrameLoop::pump()` or `pumpFor(timeout)`, the scene
  setters, and every `Platform` call. It is the only thread that touches SDL
  video and window APIs.
- `FrameLoop::create` starts one `std::jthread` that runs `runRenderWorker`.
  `~FrameLoop` sets a stop flag, bumps the doorbell, and joins. The thread is
  never detached.
- The render thread's only SDL call is `Waker::wake()`, which is
  `SDL_PushEvent` with a registered user event type. SDL documents that call as
  thread-safe. The `Platform` must outlive the `FrameLoop`.

## One frame at a time

- At most one frame is in flight. `frameInFlight()` reports it.
- While a frame is in flight, scene changes still reach the scene. Their damage
  accumulates, and the next frame covers all of it. A burst of changes therefore
  costs one extra frame, not one frame per change.
- Each frame uses one of the two `FrameArenas`. The UI thread writes the packet
  into that arena and publishes it. The render thread takes it, rasterises it,
  and releases the arena. The UI thread never writes an arena that is in flight.
- The render thread keeps its own `render::DisplayList`, reloaded from the
  packet on each frame, so its vector capacity is reused.

## Idle and wake-ups

- With no damage, `pumpFor` produces no frame and blocks in `SDL_WaitEventTimeout`
  until the timeout or an event. `LoopCounters::loopWakeups` counts only
  wake-ups caused by events or skipped events. A timeout is not a wake-up.
- The render thread sleeps on an atomic doorbell (`wait` and `notify_one`). It
  wakes only when the UI thread publishes a frame or on shutdown.
- While a frame is in flight, the UI thread waits with a bound of 1000 ms
  (`COMPLETION_CHECK_INTERVAL`). This is not a busy poll. It only protects
  against a lost wake-up: if `Waker::wake()` fails, the completion is still seen
  within one interval. A lost wake-up is therefore not an error.

## Completion and presentation

- The render thread increments `completed` with release ordering, then calls
  `Waker::wake()`. The UI thread sees the completion with an acquire load.
- On completion, the UI thread presents the frame when the window still has the
  pixel size the packet was built for. Otherwise it schedules a full repaint and
  presents nothing.
- A raster or arena error is kept with the frame. The pump that observes the
  completion returns it, and the error is cleared after it is reported. The frame
  is not presented.
- `Platform::present(window, view, rects)` converts each rectangle from
  premultiplied RGBA8 into the window surface format with `SDL_ConvertPixels`,
  then calls `SDL_UpdateWindowSurfaceRects` once. Nothing outside the rectangles
  is copied.

## Resize and damage

- A `WindowResized`, `WindowScaleChanged` or `WindowExposed` event for the
  window forces a full repaint on the next frame.
- A new pixel size resizes both targets, clears them, and forces a full repaint.
- The scene is laid out in surface pixels: the viewport equals the pixel size.
  HiDPI scaling is not applied. On a scaled display the scene is laid out in
  device pixels, not logical points.

## Judgment calls

- Presentation drops alpha. The surface has no alpha channel, so each pixel is
  written with its premultiplied colour and the frame composites over black.
- A failed `Waker::wake()` is discarded on purpose. The 1000 ms completion check
  is the recovery path. A stuck frame is therefore impossible, but presentation
  can be late by up to one interval.
- `FrameLoopDesc::beforeRaster` is a test hook. It runs on the render thread
  before each raster, receives that frame's raster buffer, and is empty by
  default. A test empties the buffer to make `render::validateTarget` fail,
  which is the only raster error reachable from the loop: the buffers are sized
  together, and damage and display lists come from the scene and builder.

## Tests

| Test | Target | What it checks |
|---|---|---|
| `frames present only the damage rect and match a CPU golden` | `nacar-test-app` | Only the damage rectangle changes on the surface, and its pixels equal `paintFull`. |
| `a resize repaints the whole surface` | `nacar-test-app` | A resize repaints every pixel. |
| `idle for 300 ms gives no frames and no wakeups` | `nacar-test-app` | No frame and no wake-up while idle. |
| `a burst of changes while the render thread is busy coalesces` | `nacar-test-app` | Changes during a busy frame coalesce into one frame. |
| `a finished frame wakes the UI thread without waiting for the completion check` | `nacar-test-app` | The render thread's wake ends the wait with one loop wake-up, not with a completion-check timeout. No wall-clock threshold is used. |
| `destroying the loop joins a render thread with a frame in flight` | `nacar-test-app` | Shutdown joins with a frame in flight. |
| `destroying an idle loop joins the render thread` | `nacar-test-app` | Shutdown joins an idle loop. |
| `a quit request is reported by pump` | `nacar-test-app` | Quit requests reach the caller. |
| `idle for 1500 ms gives no frames, no wakeups and no presents` | `nacar-test-app` | No hidden periodic wake-up beyond the 300 ms window. |
| `a lost wake-up still presents the frame through the completion check` | `nacar-test-app` | A consumed `WakeRequested` does not stall the frame; the completion check presents it within 3 s. |
| `a raster error is returned once and the next frame presents` | `nacar-test-app` | The error is returned with `INVALID_TARGET`, the loop is idle afterwards, and the next frame presents. |
| `steady frames through the frame loop allocate nothing` | `nacar-test-app-alloc` | Zero heap allocations over 200 steady frames. |
| `nacar-test-app-loop-window` | `display-app-loop-window` | A real X11 window shows a frame and then the next one. Skips with code 77 unless `NACAR_DISPLAY_TESTS=1`. |
