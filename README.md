# ptyshark

[![CI](https://github.com/yosriayed/ptyshark/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/yosriayed/ptyshark/actions/workflows/ci.yml)
[![Coverage](https://github.com/yosriayed/ptyshark/raw/badges/coverage.svg)](https://github.com/yosriayed/ptyshark/blob/badges/summary.md)
[![Release](https://img.shields.io/github/v/release/yosriayed/ptyshark)](https://github.com/yosriayed/ptyshark/releases/latest)
[![License](https://img.shields.io/github/license/yosriayed/ptyshark)](LICENSE)

`ptyshark` *(pronounced "petit-shark")* is a terminal UI for Wireshark built with Qt 6 (`Core`, `Qml`) and [QmlTui](https://github.com/qmltui/qmltui). It uses Wireshark's dissection engine (`epan`, `wiretap`) and `dumpcap` without `QtGui`, `QtWidgets`, X11, or Wayland, so you can inspect captures and capture live traffic in any terminal or over SSH.

`ptyshark` is an independent community project and is not affiliated with the Wireshark Foundation.

![ptyshark demo](doc/assets/demo.gif)

## Features

- Three-pane layout (packet list, protocol tree, hex/ASCII bytes) with resizable, dockable panes and multi-buffer byte tabs for reassembled, decompressed, and decrypted payloads.
- Wireshark display filters with live syntax checking, field autocomplete, history, and Apply/Prepare actions from Packet Details.
- Packet search (display filter, string, or hex bytes), column sorting, mark/ignore, and jump to frame.
- Out-of-process Follow Stream for HTTP, HTTP/2, TLS, QUIC, TCP, and UDP with ASCII/hex views, in-stream search, jump to packet, and file export.
- Live capture via `dumpcap` with an interface picker, traffic sparklines, BPF filters, and save/export to `.pcapng`, `.pcap`, `.gz`, or `.zst` (with optional TLS Decryption Secrets Block embedding).
- Zero-config command wrapper (`ptyshark --run -- <cmd>`) and interactive capture shell (`ptyshark --shell`) with automatic ephemeral TLS decryption (`SSLKEYLOGFILE` / `NODE_OPTIONS`), per-packet process scoping, and a docked `QmlTui.PtyView` terminal pane (plus `--wait` native-TTY mode).
- Native terminal palette by default, plus Wireshark Dark and Light themes, clipboard copy, and `--no-mouse` for terminal text selection.

## Install

### Linux and macOS

```sh
curl -fsSL https://raw.githubusercontent.com/yosriayed/ptyshark/main/install.sh | sh
```

`install.sh` installs a self-contained bundle to `~/.local/share/ptyshark` and symlinks `~/.local/bin/ptyshark` (no `sudo` or system Qt required). Downloads are verified against `SHA256SUMS.txt`. Release archives encode the linked Wireshark version (`ptyshark-<version>-ws<wireshark>-<os>-<arch>.tar.gz`), and `ptyshark --version` prints both `ptyshark` and linked Wireshark versions.

Prebuilt bundles target:

- Linux `x86_64` (`glibc >= 2.35`)
- Linux `arm64` (`glibc >= 2.39`)
- macOS `arm64` (`macOS >= 14.0`)

Common installer options:

- Pin a release: `PTYSHARK_VERSION=v0.3.0 curl -fsSL https://raw.githubusercontent.com/yosriayed/ptyshark/main/install.sh | sh`
- Custom install directory: `PTYSHARK_INSTALL_DIR=/opt/ptyshark curl -fsSL https://raw.githubusercontent.com/yosriayed/ptyshark/main/install.sh | sh`
- Offline install: download `install.sh`, the release `.tar.gz`, and `SHA256SUMS.txt` from [GitHub Releases](https://github.com/yosriayed/ptyshark/releases), verify the checksum locally, and run `sh install.sh --from-file ptyshark-*.tar.gz`
- Uninstall: `curl -fsSL https://raw.githubusercontent.com/yosriayed/ptyshark/main/install.sh | sh -s -- --uninstall`

### Windows and musl Linux

Prebuilt bundles are not published for Windows or musl Linux yet. Both require [building from source](#building-from-source). On Windows, install [Npcap](https://npcap.com/) if you need live packet capture.

### Live Capture Permissions (Optional)

Opening `.pcap` and `.pcapng` files requires no extra privileges. To capture live traffic without running as root:

- **Linux:**
  ```sh
  sudo setcap cap_net_raw,cap_net_admin+eip ~/.local/share/ptyshark/bin/dumpcap
  ```
- **macOS:** install Wireshark's `ChmodBPF` package, or run `sudo ptyshark`.

## Usage

```sh
# Open the capture interface picker
ptyshark

# Read a capture file (with an optional display filter)
ptyshark capture.pcapng
ptyshark -r http.pcap -Y "http"

# Capture live on an interface and write to disk
ptyshark -i lo -f "port 53" -w dns.pcapng

# Run a command with zero-config live capture + auto-TLS decryption
ptyshark --run -- curl -sI https://example.com
ptyshark --run --wait -- python3 fetch.py

# Open an interactive shell with auto-TLS decryption pre-wired (Linux/macOS)
ptyshark --shell

# List available capture interfaces
ptyshark -D
```

### Common Shortcuts

| Key | Action |
| --- | --- |
| `/` | Focus the display filter bar (autocomplete and history) |
| `C` | Clear the active display filter |
| `Ctrl+F`, `n` / `N` | Find packet (filter, string, or hex) and step through matches |
| `Ctrl+G` or `:` | Go to frame number |
| `A` | Field actions in Packet Details (apply/prepare filter, copy) |
| `Shift+Right` | Follow stream (`P` protocol, `D` direction, `H` hex, `/` search, `E` export) |
| `1`, `2`, `3`, `Z` | Toggle panes or zoom the active pane |
| `I`, `S` | Open interface picker, start or stop capture |
| `4` / `Shift+Tab` / `R` / `P` | Toggle Process pane, leave running PTY (also `Alt+↑`), re-run `--run` command, toggle PID filter |
| `Ctrl+O`, `Ctrl+S` | Open capture or recent files, save or export packets (`Ctrl+K` embeds TLS DSB) |
| `O` or `F2` | Open theme, packet coloring, and layout settings |
| `?` | Toggle all keyboard shortcuts |
| `Q` | Quit |

See [doc/ptyshark.adoc](doc/ptyshark.adoc) for the full CLI reference and keyboard shortcuts.

## Building from Source

`ptyshark` is a standalone CMake project that builds out of tree against an unmodified upstream [Wireshark](https://gitlab.com/wireshark/wireshark) checkout (`>= 4.7`, pinned in [`versions.env`](versions.env)).

### Prerequisites

- CMake `>= 3.22` and Ninja
- C17 and C++17 compiler (GCC, Clang, or MSVC)
- Qt `6.8+` (`Core`, `Qml`, plus `Test` when tests are enabled)
- Wireshark's core C dependencies (`glib2`, `libgcrypt`, `libpcap`, `pcre2`, `c-ares`, `libxml2`, etc.)
- Python 3 (for test suites and coverage reports)

`QmlTui` (`>= 0.6`) and `QmlTui.Dock` (`>= 0.6`) are discovered via `find_package` or fetched via `FetchContent` at the commits pinned in `versions.env`.

### Build

```sh
cmake -S . -B build -G Ninja
cmake --build build
./build/run/ptyshark capture.pcapng
```

CMake checks `WIRESHARK_SOURCE_DIR`, `../wireshark`, and `third_party/wireshark`, and clones the pinned Wireshark commit if none is found. You can also use `./scripts/build.sh [wireshark_src] [build_dir]`.

`cmake/wireshark-export.cmake` consumes Wireshark's native Qt6::Core-only `ui/qt/core/CMakeLists.txt` (`qtcore_models`) target directly without modifying your Wireshark source tree or linking `QtGui`/`QtWidgets`.

### Packaging

Build a self-contained `.tar.gz` release bundle on Linux (requires `patchelf`) or macOS:

```sh
./scripts/package.sh ../wireshark ./build-release ./dist v0.3.0
```

## Testing

Run the unit and integration suites:

```sh
ctest --test-dir build -L "Unit|Ptyshark" --output-on-failure
```

CTest labels:

- `Unit`: C++ `QTest` suites (`tst_ptyshark_units`, `tst_ptyshark_integration`) covering models, bytes layout, filter completion, colorization, telemetry, and session state.
- `Ptyshark`: `ptyshark_models` (cross-checks packet counts, display filters, frame bytes, protocol trees, and Follow Stream output against `tshark`) plus headless `QmlTui::Runner` UI scenarios.
- `Demo`: `ptyshark_demo`, which records `demo.cast` (and `demo.gif` if [`agg`](https://github.com/asciinema/agg) is installed) into the build directory. Pass `-DPTYSHARK_DEMO_UPDATE_DOCS=ON` to update `doc/assets/`.
  ```sh
  ctest --test-dir build -L Demo --output-on-failure
  ```

### Code Coverage

Clang source-based coverage (`llvm-cov`) instruments `ptyshark_core` and writes HTML, `lcov.info`, `summary.md`, and `coverage.svg` under `build-coverage/coverage/`:

```sh
cmake -S . -B build-coverage -G Ninja \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_BUILD_TYPE=Debug -DPTYSHARK_ENABLE_COVERAGE=ON
cmake --build build-coverage --target ptyshark_harness tst_ptyshark_units tst_ptyshark_integration
cmake --build build-coverage --target coverage
```

## Architecture

`ptyshark_core` wraps Wireshark's C libraries (`epan`, `wiretap`, `wsutil`, `capchild`) and pure-`Qt6::Core` item models (`PacketListModel`, `ProtoTreeModel`, and related types) behind a `QmlTui` frontend, using `dumpcap` for live capture. The production `ptyshark` binary does not link `Qt6::Gui`, `Qt6::Widgets`, `Qt6::Test`, or `QmlTui::Runner` (checked in CI on Linux and macOS). Test flags (`--inspect`, `--exercise`, `--benchmark`) and `QmlTui::Runner` hooks live in a separate `ptyshark_harness` binary.

Follow Stream runs in a cancellable `--follow-worker` subprocess that reads captures incrementally so retapping large or live captures does not stall the UI.

| Directory | Contents |
| --- | --- |
| `src/app/` | Startup, CLI options, stderr redirection, and `--follow-worker` |
| `src/core/` | Capture session state and shared types |
| `src/runtime/` | Wireshark lifecycle and C callback bridges |
| `src/models/` | Qt models (protocol tree, interfaces, files, suggestions, streams, packet bytes, coloring) |
| `src/services/` | Live capture, search, follow stream orchestration, filter autocomplete, telemetry, settings |
| `src/views/` | Custom `QmlTui` items (packet bytes view, activity sparkline) |
| `src/qml/` | QML panes, popups, components, and themes |

## License

[GPL-2.0-or-later](LICENSE) (linked with Qt 6 under LGPL-3.0 / GPL-3.0).
