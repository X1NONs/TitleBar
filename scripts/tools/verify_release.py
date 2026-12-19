#!/usr/bin/env python3
"""Static checks for the combined TitleBar metadata-overlay payload."""

from __future__ import annotations

import pathlib
import sys


def main() -> int:
    if len(sys.argv) != 3:
        print(
            "usage: verify_release.py controller.elf shellui_renderer.elf",
            file=sys.stderr,
        )
        return 2

    controller_path, renderer_path = map(pathlib.Path, sys.argv[1:3])
    try:
        controller = controller_path.read_bytes()
        renderer = renderer_path.read_bytes()
    except OSError as exc:
        print(f"ERROR: could not read release artifact: {exc}", file=sys.stderr)
        return 2

    checks = [
        (controller.startswith(b"\x7fELF"), "controller is not an ELF"),
        (renderer.startswith(b"\x7fELF"), "ShellUI renderer is not an ELF"),
        (len(renderer) > 4096, "ShellUI renderer ELF is unexpectedly small"),
        (
            controller.find(renderer) > 0,
            "exact ShellUI renderer ELF is not embedded in controller",
        ),
        (
            b"metadata controller started" in controller,
            "TitleBar controller identity marker missing",
        ),
        (
            b"/data/titlebar/titlebar.conf" in controller,
            "TitleBar configuration path missing",
        ),
        (
            b"game.detected" in controller,
            "active-game lifecycle marker missing",
        ),
        (
            b"renderer.online" in controller,
            "renderer lifecycle marker missing",
        ),
        (
            b"show_game_title=1" in controller
            and b"show_title_id=1" in controller
            and b"show_game_version=1" in controller,
            "metadata default configuration markers missing",
        ),
        (
            b"contentVersion" in controller and b"titleName" in controller,
            "installed-title metadata keys missing",
        ),
        (
            b"icon0.png" in renderer and b"LoadAsync" in renderer
            and b"ImageBox" in renderer,
            "renderer artwork (ImageBox) markers missing",
        ),
        (
            b"BackgroundOpacity" in renderer
            and b"id_titlebar_background" in renderer,
            "renderer background Panel markers missing",
        ),
        (
            b"by X1NONs" in controller
            and b"cxml://psnotification/tex_icon_system" in controller,
            "startup/error notification markers missing",
        ),
        (
            b"TCTL1:CLOSE" in renderer and b"TCTL1:CLOSE" in controller,
            "touchpad-hold close handshake markers missing",
        ),
        (
            b"unsigned __int128" not in controller
            and b"_Unwind_" not in controller,
            "C++ demangler/unwinder runtime is linked in (build flags regressed)",
        ),
        (
            b"metadata publisher started" in controller
            and b"overlay.control.ready" in controller,
            "TitleBar publisher/control channel markers missing",
        ),
        (
            b"id_titlebar_shadow" in renderer,
            "renderer text-shadow path missing",
        ),
        (
            b"titlebar: rows built" in renderer,
            "TitleBar renderer row-building marker missing",
        ),
        (
            b"TCTL1:OVERLAY:ON" in renderer
            and b"TCTL1:OVERLAY:OFF" in renderer,
            "TitleBar touchpad visibility control messages missing",
        ),
        (
            b"PBCTL1:" not in renderer,
            "PrefBar control protocol identity leaked into renderer",
        ),
        (
            b"file:///data" not in renderer,
            "renderer contains a file:///data reference",
        ),
        (
            b"cxml://psnotification" not in renderer,
            "the ShellUI renderer must not send system toasts (controller only)",
        ),
        (
            b"/dev/dce" not in controller,
            "legacy DCE performance sampler is still linked into controller",
        ),
        (
            b"stats_report" not in controller
            and b"frametime" not in controller.lower()
            and b"fan_duty" not in controller,
            "legacy performance-reporting code is still linked into controller",
        ),
        (
            b"TBHKREQ9" in controller and b"TBHKACK9" in controller,
            "TitleBar ShellUI hook protocol magic missing",
        ),
        (
            b"Control Center" not in controller
            and b"web.start" not in controller
            and b"titlebar_web_index_html" not in controller,
            "removed web Control Center code is still linked into controller",
        ),
        (
            b"overlay.status" not in controller,
            "removed overlay.status writer is still linked into controller",
        ),
    ]

    failed = [message for ok, message in checks if not ok]
    for message in failed:
        print(f"ERROR: {message}", file=sys.stderr)
    if failed:
        return 1

    print("TitleBar metadata-overlay release checks: PASS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
