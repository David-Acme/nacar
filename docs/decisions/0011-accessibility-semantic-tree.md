# 0011. Accessibility: one semantic tree, thin platform adapters, AT-SPI2 over D-Bus

Status: Proposed, 2026-12-15. Result of spike S5 (`docs/spikes/s5-a11y.md`). Not accepted until the open items below are closed.

## Context

nacar targets Windows, macOS, iOS, Android and Linux from one C++20 code base (0004). Each platform exposes accessibility through its own API: UI Automation (Windows), NSAccessibility (macOS), UIAccessibility (iOS), AccessibilityNodeInfo (Android) and AT-SPI2 over D-Bus (Linux). The proposal in the research notes (section 15) plans one semantic tree owned by nacar, with a thin adapter per platform.

Spike S5 tested that plan on Linux and on the mapping, and measured the cost of keeping the tree in sync:

- A semantic model of 10 roles, 15 states and 2 actions maps onto all five APIs for the roles the demo tree uses. Where a platform has no equivalent, the gaps are listed in the spike document.
- AT-SPI2 works without GTK. A libdbus adapter that serves the Accessible, Component, Action, Text, Value, Selection and Cache interfaces passed 31 checks from a libatspi client on a private a11y bus, on the shared bus that libatspi uses by default. libatspi opens a peer connection only when the application returns an address it can open (`atspi/atspi-misc.c`, `get_application()` and `handle_get_bus_address()`), so a peer server is optional. The first adapter failed because it returned the shared bus address as a peer address.
- At 10,000 nodes (Release, five process runs, semantic tree only), the change journal costs about 50 ns per change and about 4.6 us per 100-change frame. A full-snapshot copy and diff costs about 0.67 ms per frame. Live heap is about 498 bytes per node.
- The adapter's wire cost at 10,000 nodes (cache payload, eager vs lazy registration) was not measured. Nothing was run on Windows, macOS, iOS or Android.

## Decision

1. nacar owns one semantic tree: stable node ids, role, name, states, actions, bounds, text (with caret and selection), numeric value, children and live-region announcements. Widgets write to the tree and never call a platform API.
2. Sync is journal-first. Each mutation appends a typed change (child added, state set, name, text insert and delete, caret, selection, value, announcement). Adapters consume the journal. A full snapshot diff is kept only as a fallback check, not as the sync path.
3. The model starts with the minimal set used in the spike. A role, state or action is added only when a platform mapping needs it and the spike table shows the gap.
4. Each platform gets a thin adapter that holds no state beyond what the platform requires: a UIA provider, an NSAccessibility bridge, UIAccessibilityElement objects, an AccessibilityNodeInfo provider through AccessibilityNodeProvider, and the AT-SPI2 adapter.
5. On Linux, AT-SPI2 is implemented directly over D-Bus, with no GTK and no link against libatspi (LGPL-2.1-or-later). The D-Bus library is libdbus or sd-bus; the choice waits for the licensing review. The adapter starts on the shared accessibility bus, which is libatspi's default and needs no extra listening socket. A peer D-Bus server is an optional mode behind a switch, not a requirement.
6. Adapters stay inactive while no assistive technology is listening. On AT-SPI2 the gate is `org.a11y.Status.IsEnabled` and `ScreenReaderEnabled`, as Qt does.
7. AccessKit is the evaluated alternative. It provides adapters for UIA, NSAccessibility, AT-SPI, Android and UIKit under Apache-2.0 or MIT. This ADR does not adopt it. The choice between depending on AccessKit and writing our own adapters is an open item.

## Consequences

Good:

- One model and one journal serve five platforms. Adding a platform means one adapter, not a new tree.
- Journal sync costs tens of nanoseconds per change; a full-snapshot strategy would cost about 0.67 ms per frame at 10,000 nodes.
- AT-SPI2 needs no GTK, and the adapter links no LGPL library.

Costs and risks:

- Five adapters to write and keep in step with the model.
- Known mapping gaps: application and window roles have no UIKit equivalent, NSAccessibility splits list items into rows, UIKit has no checkbox or list role, and slider behaviour on UIKit was not read from the Apple page.
- The peer server, when enabled, listens on an abstract Unix socket. Network namespaces isolate the abstract socket namespace (network_namespaces(7)), so a client in its own network namespace cannot reach the peer server, and the peer server cannot be the only path.
- The AT-SPI2 adapter re-implements the protocol. It must follow libatspi's behaviour, which the spike found by testing, not by reading a spec. The `GetText` end offset is documented as exclusive; the adapter also accepts `-1`.
- The memory figure (about 500 bytes per node) and the wire cost are not yet known in full, so the 10,000-node budget is not set.
- Licensing: libdbus is AFL-2.1 or GPL-2.0-or-later; sd-bus is LGPL-2.1-or-later; at-spi2-core is LGPL-2.1-or-later. Each needs review before the choice is final.
- Nothing has run on Windows, macOS, iOS or Android. Those mappings rest on documentation.

Open items before this ADR can be accepted:

- Measure the adapter's wire cost at 10,000 nodes (cache payload size and latency; eager vs lazy registration). Decide the registration strategy from that measurement.
- Run a real screen reader (Orca) on a real Linux session. The spike used a libatspi test client on a headless private bus.
- Re-read the current Apple (NSAccessibility, UIAccessibilityTraits) and Microsoft (UIA) pages. The spike could only read titles and search snippets for the Apple pages.
- Review the libdbus and sd-bus licence choice and the LGPL position of at-spi2-core for the adapter.
- Decide between AccessKit and our own adapters, with a short prototype of one shared tree in AccessKit if AccessKit is still a candidate.
- Implement the activation gate (AT-SPI `org.a11y.Status`) in the adapter; the spike does not check it yet.
- Register every connection's watches in the adapter's event loop and dispatch until the queue is empty. The spike polls only the peer server's listening socket and dispatches one message per connection per 50 ms pump, in both modes.
- Measure shared-bus against peer-server load and latency before deciding whether the peer server is worth keeping.

## Sources

- Spike report with commands, raw outputs and the platform mapping: `docs/spikes/s5-a11y.md`
- UIA control type identifiers: https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-controltype-ids
- UIA control patterns overview: https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-controlpatternsoverview
- NSAccessibility role and action constants (MacOSX 10.8 SDK header): https://raw.githubusercontent.com/phracker/MacOSX-SDKs/master/MacOSX10.8.sdk/System/Library/Frameworks/AppKit.framework/Versions/C/Headers/NSAccessibility.h
- NSAccessibility (Apple): https://developer.apple.com/documentation/appkit/nsaccessibility
- UIAccessibilityTraits (Apple): https://developer.apple.com/documentation/uikit/uiaccessibilitytraits
- UIAccessibilityElement (Apple): https://developer.apple.com/documentation/uikit/uiaccessibilityelement
- AccessibilityNodeInfo (Android): https://developer.android.com/reference/android/view/accessibility/AccessibilityNodeInfo
- AccessKit: https://github.com/AccessKit/accesskit
- AccessKit Role and Action enums: https://docs.rs/accesskit/latest/accesskit/enum.Role.html and https://docs.rs/accesskit/latest/accesskit/enum.Action.html
- Qt QAccessible: https://doc.qt.io/qt-6/qaccessible.html
- Linux network namespaces and the abstract socket namespace: https://man7.org/linux/man-pages/man7/network_namespaces.7.html
- at-spi2-core transport selection (`get_application()`, `handle_get_bus_address()`): https://gitlab.gnome.org/GNOME/at-spi2-core/-/blob/main/atspi/atspi-misc.c
- at-spi2-core constants and licence: https://gitlab.gnome.org/GNOME/at-spi2-core/-/blob/main/atspi/atspi-constants.h and https://raw.githubusercontent.com/GNOME/at-spi2-core/main/COPYING
- libatspi `Atspi.Text.get_text`: https://gnome.pages.gitlab.gnome.org/at-spi2-core/libatspi/method.Text.get_text.html
- libdbus licence (secondary source): https://doc.qt.io/QtApplicationManager/qtapplicationmanager-attribution-libdbus.html
- sd-bus licence: https://github.com/systemd/systemd/blob/main/src/systemd/sd-bus-protocol.h
- GNU LGPL-2.1 text: https://raw.githubusercontent.com/systemd/systemd/main/LICENSE.LGPL2.1
