# How TitleBar works

TitleBar is a PS5 game-information overlay. Its runtime is metadata-first: it detects the active game, resolves installed-title information, publishes display packets, and lets a ShellUI renderer draw the result.

## Runtime flow

1. The controller waits for stable observations of ShellUI and the active `eboot.bin` process.
2. The process lookup obtains the game PID and Title ID using `sceKernelGetAppInfo`.
3. When a new game session is confirmed, the metadata provider reads the installed title's name and version.
4. The overlay publisher composes the selected display rows and sends a versioned packet over loopback UDP port `39030`. It repeats the packet every 250 ms so the renderer can detect stale data and recover after renderer restarts.
5. The ShellUI renderer receives and validates the packet, then draws the text rows using the configured position, size, color, shadow and layout.
6. The renderer sends visibility-toggle events to the publisher over loopback UDP port `39031`.

## Metadata sources

For a detected Title ID, the provider checks:

- `/user/app/<TITLE_ID>/sce_sys/param.json`
- `/user/appmeta/<TITLE_ID>/param.json`

It reads `titleName` and `contentVersion`. Missing values stay unavailable; TitleBar does not invent metadata.

## Components

- `src/ps5/controller/titlebar_controller.cpp`: game/ShellUI lifecycle, metadata refresh, renderer startup and retry logic.
- `src/ps5/game/game_process.cpp`: active game-process detection and Title ID lookup.
- `src/ps5/game/game_metadata.cpp`: installed-title name and version lookup.
- `src/ps5/overlay/overlay_service.cpp`: configuration, display-row composition, UDP packet publisher and visibility-control receiver.
- `src/ps5/controller/runtime_log.cpp`: independent controller/boot logging.
- `src/ps5/shellui_payload/`: the ShellUI renderer. The renderer implementation is derived from the PrefBar renderer; TitleBar-specific packet/protocol names are used.

The only PrefBar source newly brought into this rewrite is the ShellUI renderer. Existing TitleBar PS5 integration files retain their original attribution and third-party notices. TitleBar has its own controller, metadata provider and configuration/publisher. Other low-level PS5 injection and compatibility components retain their own source-file attribution and notices.

## Protocol

The packed C-compatible packet is defined in `include/titlebar/overlay_wire.h`.

- Magic: `TLBR`
- Protocol version: `10` (352-byte packet)
- Renderer data: `127.0.0.1:39030`
- Renderer control: `127.0.0.1:39031`
- Publisher heartbeat: 250 ms

The packet contains the display-ready text rows (at most three), the visual settings and the Title ID used to find the game icon (empty when artwork is off), the background opacity (0 = no panel), an options byte (hold-to-close allowed) and the overlay style (card, bar, vertical, plain). The renderer validates packet size, version, ranges, flags and string termination before accepting it.

## Configuration and runtime paths

- Configuration: `/data/titlebar/titlebar.conf`
- Debug log: `/data/titlebar/debug.log`
- Boot log: `/data/titlebar/boot.log`
- ShellUI renderer log: `/system_tmp/titlebar_shellui.log`
- ShellUI startup stage: `/system_tmp/titlebar_shellui.stage`
- ShellUI renderer-online marker: `/system_tmp/titlebar_shellui.pid`

## Scope

TitleBar is intentionally not a performance monitor. It contains no DCE FPS sampler, frametime/1% low calculations, sensor polling, or performance-reporting loop. Its recurring publisher is only a small packet heartbeat that keeps the renderer synchronized with current metadata and configuration.

## Game icon

The renderer draws the game's `icon0.png` as a single PUI `ImageBox` beside the text rows (stacked layout only). Three rules keep this safe:

1. **ShellUI cannot read `/data`**, and asking `ImageBox.LoadAsync` to load a file it cannot read can hang the console. So the renderer never loads a path it did not just write itself.
2. **The renderer stages the icon.** From the Title ID in the packet (restricted to `[A-Za-z0-9_]`), it reads `/user/appmeta/<ID>/icon0.png` or `/user/app/<ID>/sce_sys/icon0.png`, checks the PNG signature and a 4 MiB cap, and copies it to `/Temp` (or `/download`) as `tb_<ID>.png`. A failed copy leaves no file behind. `/system_tmp` is never used because it is tiny.
3. **One attempt per title.** If the icon cannot be read from inside ShellUI, the overlay silently falls back to text only and logs `artwork unavailable` once.

The widget is hidden with `Visible=false` when the overlay is toggled off or goes stale, rather than relying on widget removal. The copy for the previous game is deleted when the game changes. The staging helpers live in `include/titlebar/icon_copy.hpp` and are unit-tested on the host.

## Background panel

When `background_enabled=1` and `background_opacity` is above 0, the renderer places a black PUI `Panel` behind the icon and text. It is created first so it is drawn underneath, sized from the computed layout plus padding (not from PUI getters, which can lag behind freshly assigned text), and grows to the widest text seen so it does not pulse. Which appearance properties exist differs between firmware builds, so only geometry is required; opacity uses `BackgroundOpacity` when present and the colour's alpha otherwise. Like the icon, the panel is hidden (opacity 0, collapsed, `Visible=false`) before it is ever removed, because removal does not reliably erase widgets on every firmware.

## Closing TitleBar

Triple-clicking the touchpad only hides the overlay. Holding the touchpad button for 3 seconds (`touchpad_close=1`) closes TitleBar completely:

1. The renderer hides everything immediately and sends `TCTL1:CLOSE` to the controller.
2. The controller publishes four more packets with the overlay flag cleared (about one second), so the renderer stays hidden whatever else happens.
3. The controller exits. That also releases the instance lock, so TitleBar can be loaded again.

When a new controller starts, its packet sequence restarts at 1; the renderer notices and clears any earlier hide or close state, so a relaunched TitleBar shows the overlay again without a triple-click.

## Overlay styles

`overlay_style` is carried in the packet's `style` byte; the renderer rebuilds its widgets when it changes. All four reuse the same icon, panel and label code:

- **card**: icon left of the text (as described above).
- **plain**: card without the panel (the panel is never created).
- **vertical**: the icon sits in the corner and the text rows start below it. When anchored at the bottom the text block stays flush with the margin and the icon goes above it. The panel covers both and is as wide as the wider of the icon and the text.
- **bar**: horizontal mode is forced, left-aligned. A strip as tall as the icon plus one font height is placed flush with the top or bottom edge, the panel spans the whole screen width, and the icon and text are vertically centred in it.

## Notifications

System toasts are sent by the controller only (the renderer, running inside ShellUI, never sends any). The decision logic lives in `include/titlebar/notify_policy.hpp` and is unit-tested on the host: events at or below `debug_notify` raise a toast, each event key is rate-limited (30 s for errors and warnings, 3 s for information, 15 s for trace), a hard cap of 30 toasts per run applies, and the startup toast fires once, about 1.5 s after launch. The sender in `src/ps5/platform/notification.cpp` weak-links `sceKernelSendNotificationRequest` and silently does nothing if the loader cannot resolve it. Toasts are sent outside the log-file lock so a slow notification call cannot stall logging.
