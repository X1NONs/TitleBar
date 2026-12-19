<p align="center">
  <img src="Docs/images/logo.svg" alt="TitleBar logo" width="92%">
</p>

<p align="center">
  <a href="https://github.com/X1NONs/TitleBar/releases"><img src="https://img.shields.io/github/v/release/X1NONs/TitleBar?style=for-the-badge&color=1B742B" alt="Latest release"></a>
  <a href="https://github.com/X1NONs/TitleBar/releases"><img src="https://img.shields.io/github/downloads/X1NONs/TitleBar/total?style=for-the-badge&color=1B742B" alt="GitHub downloads"></a>
</p>

💚 [Support](#support)

A lightweight game information overlay for jailbroken PlayStation 5 consoles. TitleBar displays the active game's title, Title ID, installed version, and game artwork directly over the game.

TitleBar is a fork of [X1NONs/PrefBar](https://github.com/X1NONs/PrefBar).

## Features

- **Game information:** Display the active game's title, Title ID, and installed content version.
- **Game artwork:** Show the game's icon beside the information in supported layouts. Artwork can be disabled independently.
- **Four overlay styles:** Choose between `card`, `bar`, `vertical`, and `plain` (the card layout without a background panel).
- **Custom appearance:** Set the text color, font size, text shadow, screen margins, overlay position, and background opacity.
- **Horizontal layout:** Use a horizontal information row with configurable left, center, or right alignment and short, medium, or long spacing.
- **Independent metadata controls:** Show or hide the game title, Title ID, installed version, and game artwork separately.
- **Touchpad controls:** Triple-click the DualSense touchpad to hide or show the overlay. Holding it for three seconds can request TitleBar shutdown.
- **Automatic configuration reload:** Changes to `/data/titlebar/titlebar.conf` are picked up while TitleBar is running.
- **System notifications:** Configure the startup notification and runtime event toasts.
- **Standalone payload:** The controller and ShellUI renderer are packaged into one ELF.

## Installation

### Manual Installation

1. Download `Titlebar_V1.0.0.elf` from the [TitleBar V1.0.0 release](https://github.com/X1NONs/TitleBar/releases/tag/v1.0.0).
2. Load `Titlebar_V1.0.0.elf` on your jailbroken PS5 using your usual payload loader.
3. Start a game. TitleBar waits for the game and ShellUI to be ready, then displays the available game information.

## How to Use It

1. Load the TitleBar payload with your payload loader.
2. Start a game and allow a few seconds for TitleBar to detect the game and resolve its installed metadata.
3. **Triple-click** the DualSense touchpad button to hide or show the overlay. TitleBar keeps running while the overlay is hidden.
4. **Hold** the touchpad button for three seconds to request shutdown. This hides the overlay and exits the controller process; the ShellUI renderer may remain loaded until ShellUI restarts. Set `touchpad_close=0` to disable the hold action.

## Customization

### Configuration file

TitleBar creates its configuration file at:

```text
/data/titlebar/titlebar.conf
```

You can edit this file with [PS5 Web File Manager](https://github.com/owendswang/ps5-web-file-manager) or any other file-management method.

The default configuration is:

```ini
[overlay]
overlay=1
overlay_style=card
text_color=#F2F2F2
text_shadow=1
overlay_font=26
overlay_corner=0
overlay_x=24
overlay_y=24
overlay_horizontal=0
overlay_horizontal_spacing=medium
overlay_horizontal_align=center
background_enabled=1
background_opacity=70

[metadata]
show_game_title=1
show_title_id=1
show_game_version=1
show_game_artwork=1

[input]
touchpad_toggle=1
touchpad_close=1

[notifications]
debug_notify=1
startup_notification=1
```

### Overlay styles

Set `overlay_style` to choose the layout:

| Value | Appearance |
|---|---|
| `card` (default) | Game icon on the left, information on the right, with a background panel. |
| `bar` | A full-width strip along the top or bottom edge, with a small icon and one line of information. |
| `vertical` | Game icon in the corner, with information stacked below it. |
| `plain` | Card layout without a background panel. |

The `overlay_corner` setting accepts `0` (top-left) or `2` (bottom-left). The `overlay_x` and `overlay_y` settings control the screen margins. The `bar` style uses its own horizontal, left-aligned layout.

### Horizontal layout

Set `overlay_horizontal=1` to arrange the information in one horizontal row. Choose its alignment and spacing with:

```ini
overlay_horizontal=1
overlay_horizontal_align=center
overlay_horizontal_spacing=medium
```

Alignment accepts `left`, `center`, or `right`. Spacing accepts `short`, `medium`, or `long`. The default alignment is centered and the default spacing is medium.

### Appearance

- `text_color`: six-digit hexadecimal color in `#RRGGBB` format. The default is `#F2F2F2`.
- `text_shadow`: set to `1` to enable the text shadow or `0` to disable it.
- `overlay_font`: font size from 10 to 96. The default is 26.
- `background_enabled`: set to `1` to show the background panel or `0` to disable it.
- `background_opacity`: panel opacity from 0 to 100. The default is 70; 0 removes the panel.

TitleBar's green branding color is **`#22C55E`**. It is only a suggested text color, use any color that remains readable over your game.

### Metadata visibility

Use these independent switches in the `[metadata]` section:

| Setting | Description |
|---|---|
| `show_game_title` | Show the game's title. |
| `show_title_id` | Show the Title ID. |
| `show_game_version` | Show the installed content version. |
| `show_game_artwork` | Show the game icon where the selected layout supports it. |

Set a value to `1` to enable it or `0` to disable it.

### Notifications

The `[notifications]` section controls system toasts:

| Setting | Description |
|---|---|
| `startup_notification` | Show the TitleBar startup notification once after launch (`1` by default). |
| `debug_notify=0` | Disable runtime event toasts. |
| `debug_notify=1` | Level-1 events (error-class events, including overlay show/hide/close notices; default). |
| `debug_notify=2` | Level-1 events and warnings. |
| `debug_notify=3` | Level-1 events, warnings, and milestones/information. |
| `debug_notify=4` | Include trace-level events as well. |

Notifications are rate-limited, and TitleBar applies a per-run cap to avoid flooding the system notification area.

## Runtime Files and Networking

- Configuration: `/data/titlebar/titlebar.conf`
- Debug log: `/data/titlebar/debug.log`
- Boot log: `/data/titlebar/boot.log`
- ShellUI renderer log: `/system_tmp/titlebar_shellui.log`

TitleBar uses UDP port `39030` for overlay data and UDP port `39031` for renderer control. Both sockets are bound to loopback only.

## Build from Source

See the [build guide](Docs/BUILD.md) for the PS5 Payload SDK requirements, build commands, output files, host tests, and cleanup instructions.

For runtime architecture, metadata lookup, overlay styles, notifications, and internal paths, see [HOW_IT_WORKS.md](Docs/HOW_IT_WORKS.md).

## Support

TitleBar is free software under GPL-3.0 and will stay free either way.

Tips go directly toward API credits used for TitleBar development, debugging, and building new features. Every contribution is genuinely appreciated. 💚

| Network | Address |
|---|---|
| BTC | `bc1qse9aacl20l2kewxkr529nxvjrsnulz6x9vxf43` |
| ETH / USDC (ERC-20) | `0x5De60ca53aE6Dbd8C8B9a99a578519244D264ee0` |
| BNB (BEP-20) | `0x5De60ca53aE6Dbd8C8B9a99a578519244D264ee0` |
| SOL | `2qJYqm3pnX1jFtcG5zKtoh8KTuXE7iqqwNxCLFy2oFk3` |
| TRX (TRC-20) | `TC5BpBP4P8AcXqvYC7RtWyXfL6Xx1QR5ph` |

## Credits & License

**License:** GPL-3.0-or-later.

TitleBar is a fork of [X1NONs/PrefBar](https://github.com/X1NONs/PrefBar). Components retain their own source-file attribution and third-party notices.

Preserve the copyright and license notices when modifying or redistributing the project.

**Disclaimer:** TitleBar is unofficial PS5 homebrew. Use it at your own risk.
