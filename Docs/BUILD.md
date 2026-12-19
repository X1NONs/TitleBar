# Building TitleBar

This document describes the build workflow for the **1.0.0** source tree. TitleBar builds as one combined PS5 payload containing a controller and the embedded ShellUI renderer. There is no web server or web page in the payload. The PS5 Payload SDK is installed separately; it is not downloaded or vendored by this repository.

## Requirements

For a PS5 payload build:

- A compatible PS5 Payload SDK installation.
- The SDK's `bin/prospero-cmake` wrapper.
- The SDK target C++ runtime archives: `libc++.a`, `libc++abi.a`, and `libunwind.a`.
- CMake 3.20 or newer, GNU Make, Bash and Python 3.
- On macOS, Homebrew LLVM 18 for the SDK wrapper environment (`brew install llvm@18`).

For host tests, install a host C and C++ compiler.

Set the SDK root if it is not installed at the default location:

```sh
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
```

`PS5_PAYLOAD_SDK` must point to the SDK root, not its `bin/` directory.

## Build the combined PS5 payload

From the repository root:

```sh
make payload
```

The build script validates the SDK, configures CMake, builds the versioned renderer ELF and controller ELF, embeds the renderer into the controller, runs static release checks, and stages the combined payload.

The **1.0.0 release payload** is:

```text
dist/Titlebar_V1.0.0.elf
```

The versioned intermediate artifacts are:

- `build-ps5/TitleBar_controller_v1.0.0.elf` — controller containing the embedded renderer.
- `build-ps5/TitleBar_ShellUI_v1.0.0.elf` — intermediate ShellUI renderer.

Only the combined `Titlebar_V1.0.0.elf` payload is intended for release distribution. The renderer ELF is an intermediate build artifact and must not be uploaded as the user-facing payload.

The Git tag for this release is `v1.0.0`. Publish the combined ELF as the release asset named exactly `Titlebar_V1.0.0.elf`. Do not commit generated build output or release binaries to the source repository.

A successful cross-build or static verifier is not a substitute for loading the payload and testing it on a PS5.

## Lean build

Neither the controller nor the renderer uses exceptions, RTTI, `new`/`delete` or STL containers, so both are compiled with `-fno-exceptions -fno-rtti` and without unwind tables. This keeps the C++ demangler and unwinder out of the binaries. Symbol tables are stripped by default. For a symbolised build while debugging:

```sh
TITLEBAR_STRIP=OFF make payload
```

`scripts/tools/verify_release.py` fails the build if the C++ runtime bloat or removed features reappear.

## Host tests

Host tests do not require the PS5 SDK and do not produce a PS5 payload:

```sh
make test
```

The current host suite covers:

- Overlay packet size, structure, flag/range and string validation.
- Touchpad triple-click edge detection.
- ShellUI hook protocol and firmware-backend selection.
- Crash-strike tracking.
- Notification policy and game-icon copy validation.

## Cleanup

```sh
make clean       # removes build-host/ and build-ps5/
make distclean   # also removes dist/
```

## Troubleshooting

- **SDK not found:** set `PS5_PAYLOAD_SDK` to the SDK root and confirm `bin/prospero-cmake` exists and is executable.
- **C++ runtime archive missing:** confirm all three required archives are installed under the SDK's `target/` directory.
- **macOS LLVM error:** install Homebrew LLVM 18 with `brew install llvm@18`.
- **Release verification failure:** inspect the first failed check and the intermediate ELF files. Do not bypass failed checks without identifying the cause.
- **Payload builds but does not run:** a successful cross-build does not establish firmware/runtime compatibility. Include the exact firmware, loader environment and TitleBar logs in a report.
