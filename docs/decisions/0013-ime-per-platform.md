# 0013. IME per platform: adapters, the mobile option and the editor text store

Status: Proposed, 2026-12-15. Result of spike S4 (`docs/spikes/s4-ime.md`).
The owner accepts or rejects it; nothing here is in the build yet.

## Context

The F2 editor needs composition (IME) text on every platform. Proposal §14.3
names one adapter per platform and leaves open whether mobile uses an own editor
(option A: our text, fed by the platform input protocol) or a native text field
overlaid on the screen (option B; proposal §28, decision 4). Spike S4 checked
each assumption of §14.3 against the source of SDL3 3.4.16, the version Conan
Center ships (`sdl/3.4.16`, release tarball sha256
`7322236cd12090c3eb40b9728be4d49c76f66ad17d04369584d4ecad5cf77c68`), and
measured the Linux paths headless in Docker. Windows, macOS, iOS and Android
are source and documentation results only; nothing was run on those systems.

| Proposal §14.3 assumption | Result |
|---|---|
| Windows: own TSF, because SDL3 uses IMM32 | Verified. SDL3 uses IMM32 only (`src/video/windows/SDL_windowskeyboard.c`, `ImmGetContext` at line 418 and onward). `SDL_msctf.h` declares TSF interfaces but nothing creates a thread manager. GLFW and winit were not read. |
| macOS: SDL's `NSTextInputClient` unless S4 finds it insufficient | Insufficient for an editor. `SDL3TranslatorResponder` (`src/video/cocoa/SDL_cocoakeyboard.m:39`) returns `nil` from `attributedSubstringForProposedRange` (lines 182-185), sends a Backspace for a `replacementRange` in `insertText:` and ignores it in `setMarkedText:`, drops marked-text attributes, and returns the input rectangle for any range from `firstRectForCharacterRange` (lines 161-181). |
| Linux: text-input-v3 and IBus through SDL3 | Partly refuted. On Wayland SDL3 uses text-input-v3 (`src/video/wayland/SDL_waylandkeyboard.c`). On X11 SDL3 uses XIM, not IBus D-Bus, and by default receives no composition events: 0 `SDL_EVENT_TEXT_EDITING` events in 5 of 5 runs, against 14-16 per run with the hint (see the spike document). |
| Android: own `InputConnection` | Verified, but SDL3's version is a partial emulation: a hidden `EditText` as fake buffer, and composition is sent as committed text (`SDLInputConnection.java:85-129`). |
| iOS: own `UITextInput` | Refuted as stated. SDL3 does not implement `UITextInput`. It uses a hidden `UITextField` with a 64-space placeholder, diffs the committed text, and never sends `SDL_EVENT_TEXT_EDITING` (`src/video/uikit/SDL_uikitviewcontroller.m:273-274`, `568-606`). |

What each platform exposes and drops is listed in the spike document. The
points that shape the decision:

- SDL3 on X11 creates its input context with `XIMPreeditNothing` unless
  `SDL_HINT_IME_IMPLEMENTED_UI` contains `composition` (`src/video/x11/SDL_x11keyboard.c:727`
  for the hint, `757-768` for the `XCreateIC` calls). The input method then draws its
  own preedit and SDL sees only commits.
- SDL3 on Wayland sends `set_content_type`, `set_cursor_rectangle`, `enable`,
  `commit` and `disable`. It never sends `set_surrounding_text`, and it ignores
  `delete_surrounding_text` (`src/video/wayland/SDL_waylandevents.c:3103-3109`).
- A native text field gives every item of the checklist from the platform. A
  custom editor gives each item only through the full platform contract.

## Decision

1. One adapter per platform, each translating its protocol into the text store
   below. Nothing else touches the platform input API.
   - Windows: an own TSF text service. The text store implements
     `ITextStoreACP` and the sinks that the thread manager needs for compositions
     (`ITfContextOwnerCompositionSink`, `ITfTextEditSink`). The minimum set of
     `ITextStoreACP` methods is listed in the spike document. Chromium
     (`ui/base/ime/win/tsf_text_store.cc`) and Firefox (`widget/windows/TSFTextStore.cpp`)
     are the references. IMM32 is not used by the editor.
   - macOS: an own `NSTextInputClient` on nacar's view. SDL's responder is not
     reused.
   - Linux X11: SDL3 events, with `SDL_HINT_IME_IMPLEMENTED_UI=composition` set
     before the window is created. The measured results are in the spike document.
   - Linux Wayland: SDL3's text-input-v3 path for F2. Its gaps (no surrounding
     text, no delete-surrounding) are accepted until a feature needs them. Then
     nacar gets its own text-input-v3 adapter. The measurements used fcitx5 with
     no IBus daemon. Desktops that run an IBus daemon take SDL's IBus client path,
     which is not measured; F2 must test it before Wayland is accepted.
   - Android and iOS: option B (decision 2).
2. Mobile uses option B. Text entry is a native field (`EditText` on Android,
   `UITextField` or `UITextView` on iOS) placed over the nacar text field's
   rectangle while it is being edited, and the field's text is copied back to the
   editor on each change. Reasons: every item of the checklist works through the
   platform field (Gboard, CJK, dictation, autocorrection, swipe, selection
   handles, autofill, TalkBack and VoiceOver), while option A needs the full
   contract (real surrounding text, composing region, extracted text, cursor
   anchors, handles, autofill and accessibility trees). SDL3, the closest prior
   art, ships a partial option A that loses composition on iOS and turns
   composition into commits on Android. Cost of B: the overlay must follow the
   nacar layout (scroll, insets, rotation, keyboard), and its look is the
   platform's. Accepted for F4; option B is not measured on devices here.
3. The editor's text store (the one contract every adapter uses):
   - Text is stored as UTF-8. Positions are offsets in grapheme clusters inside
     the editor, and every adapter converts to its own unit: UTF-16 code units for
     TSF (ACP), `NSTextInputClient`, `InputConnection` and `UITextInput`; UTF-8
     bytes for text-input-v3. SDL3 converts between units itself (UTF-8 characters
     on Wayland, UTF-32 on Cocoa), so the adapter layer must not assume one.
   - Read and write happen under a lock, the TSF model. A read lock covers
     `text(range)`, `selection()` and `surroundingText(before, after)`; a write
     lock covers `replace(range, text)`, `setSelection(range)`,
     `setComposition(range, text, selection)` and `endComposition(commit | cancel)`.
   - Geometry is in screen coordinates: `rectForRange(range)`, `caretRect()` and
     `textInputArea()`. Candidate windows and the platform field use them.
   - Notifications back to the adapter: `selectionChanged`, `textChanged`,
     `compositionChanged`.
   - Optional, reported as unsupported rather than faked: `reconvert(range)`
     (Japanese and Windows reconversion), `deleteSurrounding` as a separate
     operation, and per-character attributes of the composition.

## Consequences

- The Windows TSF adapter is the largest desktop piece: COM objects, a thread
  manager per editor, and a document manager with one context. Its tests run on
  the Windows runner of CI (ADR 0004); Wine is not a substitute.
- The Linux X11 path needs the composition hint in the platform layer, with a
  test that asserts the hint is set before window creation.
- Linux input-method defaults can silently disable composition. The packaged
  anthy starts in Latin input mode (`input-mode` 3), and the packaged libpinyin
  has English input on by default. With those defaults the engines passed every
  letter through. Linux tests must pin the IM state and assert that composition
  events arrive.
- SDL3 emits no `SDL_EVENT_TEXT_EDITING_CANDIDATES` on Linux: 0 events in 25 runs,
  and the source has one sender, on Windows. A candidate list drawn by nacar on
  Linux would need its own adapter; until then the candidate popup is the IM's own.
- The measured Wayland runs used fcitx5 without an IBus daemon. The SDL IBus
  client path, which an IBus desktop takes, is unmeasured and is the main open
  risk for Linux Wayland.
- Mobile option B adds an overlay layer per platform. It is the first place the
  F4 work shows its cost; the reference phones test it.
- The text store's UTF-16 and UTF-8 conversions are a shared source of bugs. They
  belong to the base text layer (S2, ADR 0016) with tests on combining marks and
  emoji.
- ADR numbers: proposal Appendix C lists 0013 for the GPU layer and 0017 for IME.
  This draft uses 0013 as the brief requires; the owner decides the final number.

## Sources

- SDL 3.4.16 source, the Conan Center recipe `sdl/3.4.16` (recipe revision
  `76efb5be51753fb7128e5f41c73fcb92`) and the release tarball
  `https://github.com/libsdl-org/SDL/releases/download/release-3.4.16/SDL3-3.4.16.tar.gz`.
  File and line references in this record are to that tarball.
- Text-input-v3 protocol, requests and events: https://wayland.app/protocols/text-input-unstable-v3
- ITextStoreACP interface and its methods: https://learn.microsoft.com/en-us/windows/win32/api/textstor/nn-textstor-itextstoreacp
- Text Services Framework overview: https://learn.microsoft.com/en-us/windows/win32/tsf/text-services-framework
- Chromium TSF text store: https://chromium.googlesource.com/chromium/src/+/HEAD/ui/base/ime/win/tsf_text_store.cc (search snapshot only)
- Firefox TSF text store: https://searchfox.org/firefox-main/source/widget/windows/TSFTextStore.cpp
- NSTextInputClient: https://developer.apple.com/documentation/appkit/nstextinputclient (the page did not render in this session; the method semantics here come from SDL's source and a secondary archived reference)
- UITextInput: https://developer.apple.com/documentation/uikit/uitextinput (did not render; see the spike document)
- UITextInteraction at WWDC 2019 session 224: https://developer.apple.com/videos/play/wwdc2019/224/
- InputConnection: https://developer.android.com/reference/android/view/inputmethod/InputConnection
- GameTextInput (AGDK): https://developer.android.com/games/agdk/add-support-for-text-input
- Android autofill for custom views: https://developer.android.com/identity/autofill/autofill-optimize
- Measurement evidence: `spikes/s4-ime/harness/` and `spikes/s4-ime/results/` on branch `spike-s4-ime`, including the packaged IBus anthy and libpinyin GSettings schemas and the anthy `engine.py` read in the measurement image (Arch `ibus-anthy` 1.5.18-1, `ibus-libpinyin` 1.16.5-5).
