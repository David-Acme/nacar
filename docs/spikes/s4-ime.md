# S4: IME composition per platform

Status: spike result, 2026-12-15. Branch `spike-s4-ime`, spike code in
`spikes/s4-ime/` (never merged into the root build). Decision record: ADR 0013
(`docs/decisions/0013-ime-per-platform.md`, Proposed).

## Question

Proposal §14.3 (`propuesta-nacar-v2-cpp.md`) assigns one IME adapter per
platform and leaves open (§28, decision 4) whether mobile uses an own editor
(option A: our text, fed by the platform input protocol) or a native text
field overlaid on the screen (option B). The question has three parts:

1. Verify or refute each adapter assumption of §14.3 against the source of
   SDL3 at the version Conan Center ships (`sdl/3.4.16`).
2. Measure what SDL3 delivers and drops on Linux X11 and Wayland, headless.
3. Fill the mobile checklist (Gboard, iOS keyboard, CJK, dictation,
   autocorrect, swipe, selection handles, autofill, screen readers) for option A
   and option B, and recommend an IME design per platform.

## Method

- **Linux (measured).** A probe program (`spikes/s4-ime/src/ime-probe.cc`)
  links SDL3 3.4.16 from Conan Center and logs every `SDL_EVENT_TEXT_EDITING`,
  `SDL_EVENT_TEXT_EDITING_CANDIDATES`, `SDL_EVENT_TEXT_INPUT` and key event with
  timestamps from `SDL_GetCurrentTime` (`CLOCK_REALTIME`, nanoseconds since the
  epoch; the harness reads the same clock with `date +%s%N`). It runs inside the Docker image `nacar-s4-ime`
  (Arch Linux, packages listed below) against a private Xvfb (X11 run) or
  headless sway (Wayland run), with a private D-Bus session. Input is driven
  with xdotool (X11) and wtype (Wayland). Each configuration was run 5 times;
  the tables give the median and the min..max range.
- **Windows, macOS, iOS, Android (read only).** SDL3 3.4.16 source from the
  Conan cache, plus official documentation fetched in this session. Nothing
  was run on those systems.
- **Android emulator.** Read-only `adb` queries only (`ime list -a`,
  `settings get`, `getprop`). No app installed, no setting changed, the
  emulator was not started or stopped.
- **Isolation.** No window was opened on the owner's desktop: every host
  command ran with `DISPLAY` and `WAYLAND_DISPLAY` unset, and the containers
  received no host X11 socket, Wayland socket, `/run/user` or D-Bus socket.

## Machine and versions

Hardware (`lscpu`): AMD Ryzen 7 5825U with Radeon Graphics, 8 cores, 16
threads, 30 GiB RAM. GPU (`vulkaninfo --summary`, run with DISPLAY and
WAYLAND_DISPLAY unset): `AMD Radeon Graphics (RADV RENOIR)`, integrated,
vendor `0x1002`, Mesa 26.2.7-arch1.1. Kernel `6.18.63-2-lts x86_64`, Arch Linux.

Host: Docker server 29.9.3; GCC 16.2.1; CMake 3.31.6; Ninja 1.13.2; Conan
2.30.0.

Container image `nacar-s4-ime` (built from `archlinux:latest` with
`spikes/s4-ime/harness/Dockerfile`, removed at the end of the spike):
sway 1:1.12-4, fcitx5 5.1.25 with fcitx5-anthy and fcitx5-chinese-addons,
ibus 1.5.35 (`ibus version` prints `1.5.35-rc1`) with ibus-anthy 1.5.18 and
ibus-libpinyin 1.16.5, xorg-server-xvfb 21.1.26, xdotool 4.20260303.1, wtype
0.4, dbus 1.16.6, Conan 2.30.0. SDL3 3.4.16 is built inside the container from
the Conan Center recipe (see Reproduce).

The Arch repository's `sdl3` package is 3.4.22; it was not used, so that the
measurements match the Conan Center version.

## Source findings (SDL3 3.4.16)

Paths are relative to the SDL tarball root. The source read is the Conan cache
copy of `sdl/3.4.16` (`~/.conan2/p/<package>/s/src`); the tarball is
`https://github.com/libsdl-org/SDL/releases/download/release-3.4.16/SDL3-3.4.16.tar.gz`
(sha256 `7322236cd12090c3eb40b9728be4d49c76f66ad17d04369584d4ecad5cf77c68`,
from the Conan Center recipe `conandata.yml`).

### Windows

- SDL uses **IMM32 only**. `src/video/windows/SDL_windowskeyboard.c` calls
  `ImmGetContext` (lines 418, 506, 728, 1001), `ImmAssociateContext` (444, 459,
  472), `ImmSetCompositionWindow` (749) and `ImmSetCandidateWindow` (763),
  reads the composition with `ImmGetCompositionStringW` (811-857), and handles
  `WM_IME_SETCONTEXT`, `WM_IME_STARTCOMPOSITION` and `WM_IME_COMPOSITION`
  (1063-1127).
- SDL reports composition as `SDL_SendEditingText` (lines 930-947), committed
  text as `SDL_SendKeyboardText` (892) and the candidate list as
  `SDL_SendEditingTextCandidates` (976, 990). The function is defined at
  `src/events/SDL_keyboard.c:877`, and no other file calls it.
- **TSF is declared, not used.** `src/video/windows/SDL_windowsvideo.h` includes
  `<msctf.h>` (line 39) and `SDL_msctf.h` (line 41), which declares `ITfThreadMgr`
  and related vtables. No `CoCreateInstance` for `CLSID_TF_ThreadMgr` exists in
  the source (checked with a grep for `CLSID_TF`, `ITfThreadMgr` and `msctf`).
- Consequence for a custom editor: SDL3 cannot give reconversion, surrounding
  text or the full `ITextStoreACP` contract. Those need an own TSF text service.

### macOS

- `SDL3TranslatorResponder` (`src/video/cocoa/SDL_cocoakeyboard.m:39`) is an
  `NSView` that adopts `NSTextInputClient`. SDL attaches it to the window's
  content view and makes it first responder (lines 434-441).
- Implemented: `insertText:replacementRange:` (63, sends `SDL_SendKeyboardText`
  at line 92), `doCommandBySelector:` (95), `hasMarkedText` (103), `markedRange`
  (108), `selectedRange` (113), `setMarkedText:selectedRange:replacementRange:`
  (118, sends `SDL_SendEditingText` at line 143 with UTF-32 cursor offsets),
  `unmarkText` (151), `firstRectForCharacterRange:actualRange:` (161),
  `conversationIdentifier` (188), `characterIndexForPoint:` (196),
  `validAttributesForMarkedText` (207).
- Gaps for an editor: `attributedSubstringForProposedRange` returns `nil`
  (lines 182-185), so no surrounding text can be read back. `insertText:` sends
  one Backspace key press when `replacementRange.location` is not -1 (lines
  86-90) and does not replace the range. `setMarkedText:` does not use its
  `replacementRange` (lines 118-150). Marked text is sent as a plain string,
  with no attributes. `firstRectForCharacterRange` returns the input rectangle
  `_inputRect` for any requested range (lines 161-181).
- Conclusion: SDL's responder is enough for basic typing and CJK composition, but
  not for an editor with reconversion, surrounding text or per-range geometry.
  nacar needs its own `NSTextInputClient`.

### Linux X11

- SDL3 uses **XIM**, not the IBus D-Bus client. `src/video/x11/SDL_x11keyboard.c`
  sets the locale and calls `XOpenIM` (lines 163-179). `XFilterEvent` is called
  at `src/video/x11/SDL_x11events.c:1085`, inside `if (SDL_TextInputActive(...))`
  (lines 1083-1085), and at line 1277.
- `X11_CreateInputContext` (`src/video/x11/SDL_x11keyboard.c:721`, called from
  `SDL_x11window.c:388`) creates the input context with
  `XIMPreeditNothing | XIMStatusNothing` (lines 767-768) unless the hint
  `SDL_HINT_IME_IMPLEMENTED_UI` contains `composition` (test at line 727). Only
  then does it create the context with `XIMPreeditCallbacks | XIMStatusCallbacks`
  (lines 757-758). The only `SDL_SendEditingText` calls in `src/video/x11` are at
  lines 552 and 582, in the preedit handling. Without the hint the context has no
  preedit callbacks, and the measurement shows **0 `SDL_EVENT_TEXT_EDITING` events**
  (measured below).
- The XIC spot is derived in `X11_UpdateTextInputArea` (`SDL_x11keyboard.c:822`):
  x = rect.x + cursor, y = rect.y + rect.h (lines 829-830), set with
  `XNSpotLocation` (line 832).
- The IBus D-Bus client (`src/core/linux/SDL_ibus.c`) is compiled only when
  `pkg-config` finds `ibus-1.0` at build time (`CMakeLists.txt:1956`, which also
  sets `SDL_USE_IME` at line 1966). X11 does not call any `SDL_IME_*` function
  (grep over `src/video/x11` finds nothing). The Wayland backend does:
  `SDL_waylandkeyboard.c:36` calls `SDL_IME_Init()`, and `SDL_waylandevents.c:2170`
  offers key events to `SDL_IME_ProcessKeyEvent`.
- Dispatcher: `src/core/linux/SDL_ime.c:43-84` selects fcitx when
  `SDL_IM_MODULE=fcitx` or `XMODIFIERS` contains `@im=fcitx`, and IBus otherwise.
  The fcitx client is `src/core/linux/SDL_fcitx.c` (it sends `SDL_SendEditingText`
  at lines 192-195). The Wayland runs unset both variables, so the IBus client is
  the one selected.

### Linux Wayland

- SDL3 uses **text-input-v3** (`src/video/wayland/SDL_waylandkeyboard.c`).
  Requests it sends: `enable` (line 65), `set_content_type(hint, purpose)` (68),
  `set_cursor_rectangle` (82, 240), `commit` (88, 245), `disable` (100). The
  cursor rectangle is derived from `SDL_SetTextInputArea` and divided by
  `pointer_scale` (lines 69-78, 228-233).
- Requests it never sends: `set_surrounding_text`, `set_text_change_cause`.
- Events it handles (`src/video/wayland/SDL_waylandevents.c`):
  `preedit_string` (3069-3094) converts the cursor offsets from bytes to UTF-8
  characters and calls `SDL_SendEditingText`; `commit_string` (3096-3101) calls
  `SDL_SendKeyboardText`; `delete_surrounding_text` is a no-op with a FIXME
  (3103-3109); `done` (3111-3120) sends an empty editing text when the round had
  no preedit; `enter` and `leave` are no-ops (3055-3067).
- Consequence: no surrounding text reaches the IME, and delete-surrounding from
  the IME is dropped. Preedit styling does not exist in text-input-v3 (the
  protocol has only cursor offsets), so none is lost.
- The IBus client is also initialized on the Wayland path (`SDL_waylandkeyboard.c:36`).
  Whether it connected in the measured setup was not checked; fcitx5 can expose an
  IBus frontend. In every measured run the composition arrived through
  text-input-v3 (see the raw evidence in the Measurements section).

### Android

- `SDLInputConnection` (`android-project/app/src/main/java/org/libsdl/app/SDLInputConnection.java`)
  extends `BaseInputConnection` over a hidden `EditText` (lines 10-16).
  `SDLDummyEdit.java` returns it from `onCreateInputConnection` with
  `IME_FLAG_NO_EXTRACT_UI` (lines 56-61).
- `commitText` (49) and `setComposingText` (58) call `super` and then `updateText()`.
  `updateText()` (85-129) diffs the editable against the last committed text,
  sends synthetic backspaces for the removed part (`nativeGenerateScancodeForUnichar('\b')`,
  lines 106-110) and sends the new part with `nativeCommitText` (127).
  **Composing text is therefore committed on every change**: the native side
  sees committed text, never a composition.
- `nativeCommitText` (`src/core/android/SDL_android.c:1592-1600`) calls
  `SDL_SendKeyboardText`. There is no `SDL_SendEditingText` on Android.
- `SDLInputConnection.deleteSurroundingText` (lines 67-82) turns a backspace into `\b` scancodes. The
  `getTextBeforeCursor`/`getExtractedText` contexts come from the hidden
  `EditText`; this is a source reading, not run on a device.
- `updateText` has a FIXME that says the code does not handle graphemes
  (`SDLInputConnection.java:103`).

### iOS

- No `UITextInput` implementation. `src/video/uikit/SDL_uikitviewcontroller.m`
  creates a hidden `SDLUITextField` (`SDL_uikitviewcontroller.h:34`, implemented at `SDL_uikitviewcontroller.m:58`;
  created at line 274)
  whose text is a 64-space placeholder (273), so backspace can be detected by
  diffing (568-606).
- The field's `textContentType` and `autocorrectionType` are set from SDL hints
  (lines 400-468), so autofill and autocorrection are configured through the
  platform field, not through an own protocol.
- Composition is never reported: `textFieldTextDidChange` (568) returns early
  while `markedTextRange` is set (570), and commits arrive only through
  `SDL_SendKeyboardText` (604) and `SDL_SendKeyboardUnicodeKey` (601). Grep for
  `SDL_SendEditingText` in `src/video/uikit` finds nothing.
- Consequence: in SDL3 on iOS, a Japanese or Chinese composition is invisible to
  the application until it is committed. That is the gap option A has to close.

## Assumptions of §14.3

| §14.3 assumption | Result on source | Result on measurement |
|---|---|---|
| Windows: own TSF, because SDL3 uses IMM32 | Verified: IMM32 only; TSF declared but unused. GLFW and winit not read. | Not run here (no Windows, Wine not installed on the host, MinGW not present). |
| macOS: NSTextInputClient of SDL, unless S4 finds it insufficient | Insufficient for an editor: no surrounding text, no attributes, no range geometry, `replacementRange` ignored. | Not run here. |
| Linux: text-input-v3 and IBus through SDL3 | Partly refuted: X11 uses XIM, and the IBus D-Bus client is on the Wayland key path only. | Measured. X11 composition needs the composition hint (0 TEXT_EDITING events without it, 14-16 with it). Wayland text-input-v3 carried composition with fcitx5 (16-18 TEXT_EDITING events per run). |
| Android: own `InputConnection` | Verified, but SDL's version commits composition as text. | Emulator read only. |
| iOS: own `UITextInput` | Refuted: SDL3 uses a hidden `UITextField` and reports no composition. | Not run here. |

## Checklist: option A (own editor) and option B (native field overlay)

Rating: **works** (the platform supplies the behaviour and the overlay keeps it),
**needs work** (nacar must implement it, with a cost stated), **impossible**
(the platform API cannot provide it to a custom view). Sources are given in each
cell's row notes and in the Sources section. Nothing in this table was run on a
device; "works" for option B rests on the platform design and on SDL and
documentation evidence, and must be verified on the reference phones in F4.

### Android

| Item | A: own View + InputConnection | B: native EditText over the field |
|---|---|---|
| Gboard | needs work. SDL3's own version fakes the buffer and commits composition as text (`SDLInputConnection.java:49-129`). The contract needs real surrounding text, a composing region (`setComposingRegion`, optional since API 24) and extracted text. | works. Platform field. |
| CJK composition | needs work. Composition must be marked text with a composing region. Flutter's adaptor keeps an editing state and reports composing bounds to the IME with `updateSelection` (Flutter `InputConnectionAdaptor.java`, read through WebFetch). | works. Platform field. |
| Dictation | needs work. Voice input arrives through `commitText`; correctness depends on the same contract as Gboard. | works. Platform field. |
| Autocorrect | needs work. Needs real `getTextBeforeCursor` and `commitCorrection` (`InputConnection` reference lists `commitCorrection` as an optional method). | works. Platform field. |
| Swipe typing | needs work. A swipe arrives as one composition update of the whole word. Evidence is anecdotal (DoenetML PR #2558, a web field, not Gboard). | works. Platform field. |
| Selection handles | needs work. Drawing and dragging the handles and the loupe are the app's job; AGDK `GameTextInput` provides selection and composing region only and is "not meant for fully-fledged text editor apps". | works. Platform field draws them. |
| Autofill | needs work. The view implements `getAutofillType`, `getAutofillValue`, `autofill(AutofillValue)` and `onProvideAutofillStructure` and calls `AutofillManager.notifyValueChanged` (autofill guide). | works. The standard widgets do this already (autofill guide). |
| Screen readers (TalkBack) | needs work. A custom accessibility tree and text/selection actions for the custom view. | works, with the overlay's focus order checked. |

Android option A: no item is impossible; all nine need work, and four of them
(Gboard, CJK, autocorrect, autofill) need the full contract. SDL3's partial
version is the measured failure mode.

### iOS

| Item | A: own UIView with UITextInput | B: native UITextField/UITextView over the field |
|---|---|---|
| iOS keyboard | needs work. Adopt `UIKeyInput` and `UITextInput` and keep selected and marked ranges (an archived Apple guide says the adopting class must track them). | works. Platform field. |
| CJK composition | needs work. `setMarkedText(_:selectedRange:)` and `markedTextRange`. SDL3 reports no composition on iOS (source), so the gap is real. | works. Platform field. |
| Dictation | needs work. Dictation uses the `UITextInput` text and range methods. | works. Platform field. |
| Autocorrect | needs work. Needs `text(in:)` and `replace(_:withText:)`, and a text checker. | works. Platform field (SDL sets `autocorrectionType` on its hidden field, line 464-468). |
| Swipe / QuickType | needs work, as the keyboard row. | works. Platform field. |
| Selection handles | needs work. `UITextInteraction` (iOS 13, WWDC 2019 session 224) adds the system selection gestures and handles to a custom `UITextInput` view. Developer reports from iOS 13.4-13.5 describe handles not refreshing after programmatic selection changes. | works. Platform field. |
| Autofill | needs work. `textContentType` is a traits property; a custom view must implement it. SDL sets `textContentType` on its hidden field (lines 401-442). | works. Platform field sets `textContentType`. |
| Screen readers (VoiceOver) | needs work. Accessibility of a custom text view. | works, with focus order checked. |

iOS option A: no item is impossible; all nine need work. The main risk is that
composition has to be implemented from the protocol, because SDL3 does not do it.

### Not measured in the mobile rows

No mobile device or emulator run was made. The Android emulator is a shared
resource and only read-only queries were allowed; the iOS simulator is not
available on this Linux host. The rows above are source and documentation
results. They become measurements in F4 on the reference phones.

## Measurements: Linux

### Setup that the measurements depend on

Every configuration needed the fixes below before it measured anything. Each
fix was checked by a diagnostic before the series ran. Only the IBus A/B check
has its raw output committed (`spikes/s4-ime/results/ibus-anthy-check/`); the
other diagnostics were scratch runs under `build/` and are described in the
Diagnostics section.

| Setting | Value in the measured runs | Why |
|---|---|---|
| anthy `input-mode` (GSettings `org.freedesktop.ibus.engine.anthy.common`) | `0` (hiragana), via `GSETTINGS_BACKEND=keyfile` | The packaged schema default is `3`, which is `INPUT_MODE_LATIN` in `/usr/share/ibus-anthy/engine/engine.py:73`. In Latin mode the engine returns every letter unhandled. |
| libpinyin `english-input-mode` | `false`, via the same keyfile mechanism | The packaged schema default is `true` (`com.github.libpinyin.ibus-libpinyin.gschema.xml:228-229`). Not run in the default state. |
| SDL hint `SDL_HINT_IME_IMPLEMENTED_UI` (X11 only) | unset (`default`) or `composition`, set before the window is created | Decides whether XIM gets preedit callbacks (see Source findings). Wayland has no equivalent switch in this path, so the Wayland runs are reported once. |
| fcitx5 profile | `DefaultIM=anthy` (or `pinyin`), with the input method listed first in the group | With `keyboard-us` first, fcitx5 kept `keyboard-us` current (`fcitx5-remote -n` printed `keyboard-us`). |
| sway | `setcap -r /usr/bin/sway` inside the container, `WLR_BACKENDS=headless`, `WLR_LIBINPUT_NO_DEVICES=1` | The binary carries `cap_sys_nice=ep`; Docker's default capability set does not include it, so `execve` returned `Operation not permitted`. |
| Keyboard focus (Wayland) | `swaymsg '[app_id="ime-probe"] focus'` before and after each `wtype` call (`wayland-inner.sh`) | Sway gave the probe no keyboard focus when focus was assigned before any virtual keyboard existed. Re-issuing focus around each keystroke gave one `wl_keyboard.enter` (one in `wayland-ja-1` and one in `wayland-zh-1`) and an active fcitx5 input method. |
| Probe surface (Wayland) | one `SDL_FillSurfaceRect` and `SDL_UpdateWindowSurface` after window creation | Without a buffer the Wayland surface never mapped, so sway had no window to focus (`swaymsg` reported `No matching node`). |
| Warm-up (Wayland) | one unmeasured `Escape` keystroke and a 1 s wait before the first step | The first keystroke after focus was lost in early trials. The harness sends one unmeasured `Escape` and waits 1 s before the first step. |
| Inter-key delay (Wayland) | `wtype -d 120` | Without it, fast keystrokes in one `wtype` call bypassed the input method. |

### Commands

All commands run from the worktree root, and `ROOT` holds its absolute path
(`ROOT="$(pwd)"`). Each run is one container:

```
docker run --rm --memory=6g --name nacar-spike-s4-ime-<backend>-<mode>-<scenario>-<run> \
  -v "$ROOT:$ROOT" -w "$ROOT" nacar-s4-ime \
  sh "$ROOT/spikes/s4-ime/harness/<backend>-run.sh" "$ROOT" <scenario> <run> <mode>
```

The series was started with:

```
sh spikes/s4-ime/harness/run-all.sh "$ROOT"
```

`run-all.sh` runs, for runs 1 to 5: `x11 ja default`, `x11 ja composition`,
`x11 zh composition`, `wayland ja default`, `wayland zh default`. The Wayland
runs ignore the mode argument. Raw output of each run is in
`spikes/s4-ime/results/<name>/`, where `<name>` is `x11-<mode>-<scenario>-<run>`
or `wayland-<scenario>-<run>`.

The per-step summaries were produced with:

```
python3 -I spikes/s4-ime/harness/summarize.py spikes/s4-ime/results x11-default-ja
python3 -I spikes/s4-ime/harness/summarize.py spikes/s4-ime/results x11-composition-ja
python3 -I spikes/s4-ime/harness/summarize.py spikes/s4-ime/results x11-composition-zh
python3 -I spikes/s4-ime/harness/summarize.py spikes/s4-ime/results wayland-ja
python3 -I spikes/s4-ime/harness/summarize.py spikes/s4-ime/results wayland-zh
```

Their output is committed as `spikes/s4-ime/results/summary-<prefix>.txt`.
Re-running the command on the committed archive reproduces the latency block
(checked for `x11-composition-ja`).

### Event counts per run (5 runs each, identical in every run)

| Configuration | Input method | `SDL_EVENT_TEXT_EDITING` per run | `SDL_EVENT_TEXT_INPUT` per run | `SDL_EVENT_KEY_DOWN` per run | `SDL_EVENT_TEXT_EDITING_CANDIDATES` per run |
|---|---|---|---|---|---|
| X11, default hint, Japanese | IBus XIM, anthy | 0 | 1: `二本` | 0 | 0 |
| X11, composition hint, Japanese | IBus XIM, anthy | 16 | 1: `二本` | 0 | 0 |
| X11, composition hint, Chinese | IBus XIM, libpinyin | 14 | 1: `你好` | 2 (Down, Return) | 0 |
| Wayland, text-input-v3, Japanese | fcitx5, anthy | 18 | 1: `二歩N` | 0 or 1 (Escape, runs 1 and 3) | 0 |
| Wayland, text-input-v3, Chinese | fcitx5, pinyin | 16 | 1: `你好` | 2 (Down, Return) | 0 |

The committed text is the same in all five runs of each configuration. The X11
and Wayland Japanese runs give different committed text (`二本` and `二歩N`)
for the same key sequence. The spike does not evaluate conversion quality, so
this difference is recorded and not analyzed.

Preedit progression, from the X11 Japanese composition run 1 (`probe.log`):
`n`, `に`, `にh`, `にほ`, `にほn`, then `日本` (space), then `二本` (Down), then
the empty preedit and the commit `二本` (Return). In the Chinese runs the space
key commits the first candidate (`你好`), and the Return key reaches the
application as a key press, not as text. The Down and Return keys that follow reach the application as `keydown` events, because no composition is active at that point.

### Per-step latency (median, min..max over 5 runs)

Latency is the time from the step marker to the first probe event recorded
after it, as printed by `summarize.py`. The marker is written by the script
just before it starts the key injector, so the figure includes the injector's
start-up. These are not display latencies (no frame was captured).

X11, composition hint, Japanese (keys: `nihon`, Left, Left, Right, space, Down, Return, `kana`, Escape):

| Step | Median ms | min..max ms |
|---|---|---|
| type_nihon | 34.7 | 20.8..40.8 |
| caret_left | 11.2 | 8.4..13.3 |
| caret_left2 | 11.3 | 8.0..20.3 |
| caret_right | 9.8 | 8.1..11.7 |
| convert (space) | 15.1 | 9.9..28.5 |
| candidate_next (Down) | 12.2 | 8.5..16.5 |
| commit (Return) | 23.1 | 21.4..28.8 |
| type_kana | 25.8 | 20.4..30.1 |
| cancel (Escape) | 27.4 | 20.5..32.8 |

X11, composition hint, Chinese (keys: `nihao`, Left, Right, space, Down, Return, `ceshi`, Escape):

| Step | Median ms | min..max ms |
|---|---|---|
| type_nihao | 51.6 | 34.7..61.4 |
| caret_left | 15.0 | 12.3..20.6 |
| caret_right | 16.4 | 12.3..22.4 |
| convert (space, commits `你好`) | 11.6 | 6.9..13.2 |
| candidate_next (Down, keydown only) | 9.9 | 7.7..12.8 |
| commit (Return, keydown only) | 8.3 | 8.0..10.3 |
| type_ceshi | 36.3 | 31.6..46.5 |
| cancel | 9.7 | 9.4..14.4 |

Wayland, text-input-v3 with fcitx5, Japanese (same keys as X11):

| Step | Median ms | min..max ms |
|---|---|---|
| type_nihon | 12.7 | 10.5..15.5 |
| caret_left | 10.4 | 8.9..15.7 |
| caret_left2 | 9.2 | 8.5..14.1 |
| caret_right | 9.8 | 9.5..17.0 |
| convert | 10.6 | 8.8..23.9 |
| candidate_next | 25.8 | 22.3..38.8 |
| commit | 11.2 | 9.4..13.4 |
| type_kana | 13.1 | 11.5..15.4 |
| cancel | 9.7 | 8.9..11.5 |

Wayland, text-input-v3 with fcitx5, Chinese:

| Step | Median ms | min..max ms |
|---|---|---|
| type_nihao | 412.8 | 401.0..504.2 |
| caret_left | 14.6 | 13.2..17.9 |
| caret_right | 17.3 | 11.4..30.9 |
| convert (space, commits `你好`) | 12.0 | 9.3..15.5 |
| candidate_next | 9.5 | 8.7..10.5 |
| commit | 10.0 | 8.1..16.7 |
| type_ceshi | 38.9 | 37.9..59.0 |
| cancel | 10.0 | 9.7..10.6 |

Caveats for these tables:

- **Wayland `type_nihao` (about 0.4 s).** In the Chinese Wayland runs the first event of this step arrives 401-504 ms after its marker, in all five runs. The marker is written before the `swaymsg` focus call and the `wtype` start (`wayland-inner.sh`, `keystroke` and `step`), so Wayland figures include both. The same calls run before the Japanese steps, where the first event has a median of 12.7 ms. The cause of the extra time in the Chinese runs was not isolated.
- **X11 figures** include `xdotool` start-up, because the X11 marker is written before `xdotool` runs (`x11-inner.sh`, `step`).
- **X11 default hint, Japanese.** No preedit event exists, so the first event
  after each marker is the single commit, which arrives at the Return step. The
  rows for type_nihon, caret_left, caret_left2, caret_right, convert and
  candidate_next therefore show the time until that commit (4406.6, 3180.7,
  2542.4, 1914.8, 1282.9 and 654.0 ms medians). They are not keystroke
  latencies. The only latency that means something here is the commit row:
  **24.4 ms median (20.1..25.7)** from the Return marker to `TEXT_INPUT 二本`.
- The min..max spread is the only variability measure in these tables. No
  further statistics were computed.

### Diagnostics that changed the setup

These checks are the reason the setup table looks the way it does.

1. **IBus XIM was registered; the engine declined the keys.** `xprop -root XIM_SERVERS` returned `@server=ibus`. The Xlib diagnostic `build/scratch-s4-ime/xim-diag/xim-diag2.out` (not committed) shows the `n` and `i` key events reaching the client unfiltered as plain text (`keypress_unfiltered text=n`), so `XFilterEvent` did not consume them. The first X11 smoke test had `XIM_SERVERS` set and no `SDL_EVENT_TEXT_EDITING`.
2. **The anthy engine declined every letter with the packaged default.** The A/B check (`spikes/s4-ime/harness/ibus-anthy-check.sh`, raw output in `spikes/s4-ime/results/ibus-anthy-check/`) runs the same direct IBus client (`harness/ibus-direct.py`) in the same environment, with and without the keyfile. It is one run per mode and a diagnostic, not part of the five-run series. Each mode sends the five keystrokes `n i h o n`:
   ```
   default  input-mode=3  all 5 keys handled False
   keyfile  input-mode=0  all 5 keys handled True
   ```
   The mode values come from `gsettings get` in each run (`input-mode.txt`).
   The first version of this check set the keyfile group with a leading slash.
   GSettings ignored it and returned `3`, so the group name in the keyfile has
   no leading slash.
3. **sway could not start under Docker's default capabilities.** `execve` of
   `/usr/bin/sway` failed with EPERM, because the file carries
   `cap_sys_nice=ep`. `setcap -r` inside the throwaway container fixed it.
4. **sway assigned no keyboard focus, and the probe never mapped.** Both were
   needed before text-input-v3 could be measured. Details are in the setup
   table.
5. **The first Wayland keystroke was lost, and the fcitx5 profile order mattered.**
   Details are in the setup table.
6. **`ibus engine libpinyin` exits with status 1** although libpinyin is the active engine. The harness records `engine-switch.txt` and continues (`|| true`).

### Raw evidence for the composition runs (Wayland)

The compositor's own events reach the probe through text-input-v3, which
confirms the path measured above. Counts from the Wayland debug log
(`probe-wayland-debug.log`, client requests and events):

- Japanese run 1: `zwp_text_input_v3.preedit_string` 14, `commit_string` 1,
  `done` 18, `enter` 1; requests include `enable`, `set_content_type`,
  `set_cursor_rectangle` and `commit`.
- Chinese run 1: `preedit_string` 12, `commit_string` 1, `done` 16, `enter` 1.

## Reproduce

Requirements: Docker, a user with access to the Docker socket, network access to
`cdn.kernel.org` and the Conan Center package sources. Commands run from the
worktree root. No sudo is used; installs happen inside the containers.

1. Seed the Conan download cache with the util-linux source needed by the
   libmount chain. The Conan Center mirror returns 404 for it, and the cdn
   copy matches the recorded sha256:

   ```
   sh spikes/s4-ime/harness/seed-conan-sources.sh "$ROOT"
   ```

2. Build the image from the Dockerfile in a context directory of its own
   (the Dockerfile uses no `COPY`, so the context is empty apart from it):

   ```
   mkdir -p build/scratch-s4-ime/docker
   cp spikes/s4-ime/harness/Dockerfile build/scratch-s4-ime/docker/
   docker build -t nacar-s4-ime build/scratch-s4-ime/docker
   ```

   The copy in the context is byte-identical to the committed Dockerfile
   (checked with `cmp`).

3. Build the probe inside the container. Conan installs `sdl/3.4.16` from the
   Conan Center recipe and CMake builds `ime-probe` with `-Wall -Wextra`:

   ```
   ~/.local/bin/nacar-capped docker run --rm --memory=6g --name nacar-spike-s4-ime-build \
     -v "$ROOT:$ROOT" \
     -w "$ROOT" nacar-s4-ime \
     sh spikes/s4-ime/harness/build-in-container.sh "$ROOT"
   ```

   The binary is `build/scratch-s4-ime/probe/ime-probe`. The IBus client is compiled only when `pkg-config` finds `ibus-1.0` (`CMakeLists.txt:1956`). The `SDL_USE_IME` value of this build was not checked separately.

4. Run the five-run series (25 containers, each with `--memory=6g`):

   ```
   sh spikes/s4-ime/harness/run-all.sh "$ROOT"
   ```

   Raw output goes to `build/scratch-s4-ime/results/`. The committed copy in
   `spikes/s4-ime/results/` was taken from that directory after the series.

5. Summarize (commands in the Measurements section) and run the IBus A/B check:

   ```
   docker run --rm --memory=6g --name nacar-spike-s4-ime-ab \
     -v "$ROOT:$ROOT" \
     -w "$ROOT" nacar-s4-ime \
     sh spikes/s4-ime/harness/ibus-anthy-check.sh "$ROOT" build/scratch-s4-ime/ibus-anthy-check
   ```

## Not measured and why

- **Windows runtime (TSF, IMM32).** No Windows machine. The repository's Wine
  11.23 runs the MinGW tests headless, but its IMM32 and `msctf` are
  reimplementations, so a Wine run would not show Windows' behaviour. The brief
  marked the Wine skeleton optional; it was not done.
- **macOS and iOS runtime.** No Apple hardware or simulator here.
- **Android and iOS device behaviour.** See the mobile rows above. The Android emulator was only queried read-only (`adb -s emulator-5580 shell ime list -a -s`, `settings get secure default_input_method` and `settings get secure enabled_input_methods`). The default input method is `com.google.android.inputmethod.latin/com.android.inputmethod.latin.LatinIME`; the enabled list adds `com.google.android.tts/com.google.android.apps.speech.tts.googletts.settings.asr.voiceime.VoiceInputMethodService`. No Japanese or Chinese IME is installed. Gboard was not exercised.
- **Candidate window position on Linux.** Not measured. The IME popups were not captured: the IBus panel was disabled with `--panel disable`, the image has no IBus panel UI (`ibus-ui-gtk3` is not in the Dockerfile), no fcitx5 UI was captured, and no screenshot was taken. What was recorded: the SDL rectangle (`ready area=120,200,240,32`), the spot SDL derives for XIM (120, 232, from `SDL_x11keyboard.c:829-830`), and the `set_cursor_rectangle` request in the Wayland debug log. Whether any IM placed its popup there was not observed.
- **SDL candidate events on Linux.** `SDL_EVENT_TEXT_EDITING_CANDIDATES` was 0 in
  all 25 runs, and in source only the Windows path calls the sender. That is
  an absence in the source and the measurement, not a finding about IMs.
- **IBus daemon running on Wayland.** Not measured. With an IBus daemon,
  SDL offers each key to its IM client (`SDL_waylandevents.c:2170`); the spike
  measured the case with no IBus daemon. Whether SDL's IBus client connected to
  fcitx5's IBus frontend was not checked.
- **Other IM engines and states.** Only anthy (Japanese) and libpinyin or pinyin
  (Chinese) were measured. libpinyin was measured with `english-input-mode=false`
  only. No default-state run of libpinyin was made.
- **Dictation, autocorrect, swipe and surrounding-text behaviour on Linux.** Not
  exercised by the harness.
- **Presentation, vsync and idle power.** Not part of this question.

## Recommendation

For the Linux adapters, the measured result supports the ADR's Proposed
decisions, with the additions below.

1. **X11: set `SDL_HINT_IME_IMPLEMENTED_UI=composition` before window creation.**
   Without it SDL gives no preedit to the application (0 TEXT_EDITING events in
   five runs), and the application sees only the final commit. With it SDL
   gives the preedit progression and a commit (14-16 TEXT_EDITING events per
   run). The candidate list is not available on Linux, because SDL does not
   emit it: nacar can draw the preedit from the events, but the candidate popup
   remains the input method's own, and its position was not measured.
2. **Wayland: text-input-v3 through SDL is sufficient for Japanese and Chinese
   composition under sway with fcitx5** (preedit and commit in all 10 runs).
   Keep it for F2, accept the known gaps (no surrounding text, no
   delete-surrounding), and re-measure before relying on it with an IBus daemon
   running, which is a different key path.
3. **The default configuration of the IMs can silently disable composition.**
   On the packaged anthy and libpinyin, the defaults made the engines pass every
   letter through (anthy `input-mode` 3, Latin; libpinyin English input on). The
   Linux test images and any nacar Linux setup guide should pin or check these
   settings. This is not an SDL defect.
4. Mobile and Windows/macOS recommendations are unchanged from ADR 0013. They
   rest on source and documentation, and the reference-device tests stay in F4.

## Sources

- SDL3 3.4.16 source and recipe, see the Source findings section.
- ITextStoreACP: https://learn.microsoft.com/en-us/windows/win32/api/textstor/nn-textstor-itextstoreacp
- Text Services Framework: https://learn.microsoft.com/en-us/windows/win32/tsf/text-services-framework
- Chromium TSF text store (search snapshot): https://chromium.googlesource.com/chromium/src/+/d50b5b8a78d3d4878c98b07af006a00ed65fddd0/ui/base/ime/win/tsf_text_store.cc
- Firefox TSF text store: https://searchfox.org/firefox-main/source/widget/windows/TSFTextStore.cpp
- text-input-unstable-v3: https://wayland.app/protocols/text-input-unstable-v3
- NSTextInputClient: https://developer.apple.com/documentation/appkit/nstextinputclient (not rendered in this session; an archived 2008 reference is the only text I could read)
- UITextInput: https://developer.apple.com/documentation/uikit/uitextinput (not rendered)
- UITextInteraction, WWDC 2019 session 224: https://developer.apple.com/videos/play/wwdc2019/224/
- InputConnection: https://developer.android.com/reference/android/view/inputmethod/InputConnection
- GameTextInput (AGDK): https://developer.android.com/games/agdk/add-support-for-text-input
- Autofill for custom views: https://developer.android.com/identity/autofill/autofill-optimize
- Flutter InputConnectionAdaptor: https://github.com/flutter/engine/blob/main/shell/platform/android/io/flutter/plugin/editing/InputConnectionAdaptor.java
- DoenetML PR on swipe composition (anecdotal): https://github.com/Doenet/DoenetML/pull/2558
- Packaged IBus anthy and libpinyin GSettings schemas and the anthy `engine.py`, read in the measurement image (Arch packages `ibus-anthy` 1.5.18-1 and `ibus-libpinyin` 1.16.5-5): `/usr/share/glib-2.0/schemas/org.freedesktop.ibus.engine.anthy.gschema.xml`, `/usr/share/ibus-anthy/engine/engine.py` (line 73), `/usr/share/glib-2.0/schemas/com.github.libpinyin.ibus-libpinyin.gschema.xml` (lines 228-229).
- Measurement evidence in this repository: `spikes/s4-ime/harness/` (scripts) and `spikes/s4-ime/results/` (raw output of the five-run series and of the IBus check).
