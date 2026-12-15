# Wireshark TUI (`wstui`)

[![CI](https://github.com/yosriayed/wireshark-tui/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/yosriayed/wireshark-tui/actions/workflows/ci.yml)
[![Coverage](https://github.com/yosriayed/wireshark-tui/raw/badges/coverage.svg)](https://github.com/yosriayed/wireshark-tui/blob/badges/summary.md)
[![Release](https://img.shields.io/github/v/release/yosriayed/wireshark-tui)](https://github.com/yosriayed/wireshark-tui/releases/latest)
[![License](https://img.shields.io/github/license/yosriayed/wireshark-tui)](LICENSE)

A retained-mode terminal UI frontend for Wireshark built with Qt 6 (`Core`, `Qml`) and [QmlTui](https://github.com/qmltui/qmltui) — reusing Wireshark's real dissection engine (`epan`, `wiretap`, `dumpcap`) and core Qt item models (`PacketListModel`, `PacketListProxyModel`, `ProtoTreeModel`) without linking `QtGui`, `QtWidgets`, or requiring an X11/Wayland display server.

> [!NOTE]
> **Community project — not affiliated with official Wireshark.**
> `wireshark-tui` is an independent community project and is not an official Wireshark or Wireshark Foundation product. Builds pull directly from official [upstream Wireshark](https://gitlab.com/wireshark/wireshark) (`>= 4.7`, pinned in [`versions.env`](versions.env)) and apply the [`qtcore_models` decoupling patch (wireshark/wireshark!28864)](https://gitlab.com/wireshark/wireshark/-/merge_requests/28864) inside a build-directory overlay (`patches/wireshark-qtcore-models.patch`) without modifying your Wireshark source tree — automatically switching to Wireshark's native `qtcore_models` target once the MR lands upstream.

![Wireshark TUI demo](doc/assets/demo.gif)

## Features

- **Three-Pane Dissection Workspace** — Packet List (with interactive column sorting, packet mark/ignore, and cancellable `Esc` progress for long load/filter/search/sort operations), expandable Protocol Details tree, and synchronized Hex/ASCII Packet Bytes powered directly by Wireshark's `epan`/`wiretap` engine, running in any terminal (including over SSH) with no X11/Wayland display server.
- **Multi-Buffer Packet Bytes** — Data-source tabs (`[` / `]`) automatically surface reassembled, decompressed (e.g. Brotli/gzip), and decrypted payloads alongside raw frame bytes, with bidirectional field ↔ byte highlighting.
- **Display Filter with Autocomplete & History** — Live syntax validation, field/operator suggestions (`/`), and persisted filter history recall (`↑`/`↓`, `Ctrl+P`/`Ctrl+N`).
- **Apply / Prepare as Filter from Packet Details** — Trigger Field Actions (`A`, leaf `Enter`, or right-click) on any protocol field to apply or prepare `Selected`, `Not Selected`, `And`, or `Or` filters, or copy the filter expression or field value.
- **Find Packet & Go to Frame `#`** — Non-modal inline Find bar (`Ctrl+F`) supporting Display Filter, String (Packet Details, List, or Bytes with case-sensitivity toggle), and Hex Bytes with `n`/`N` match stepping, plus direct frame jump (`Ctrl+G` or `:`).
- **Multi-Protocol Follow Stream** — Process-isolated Follow Stream (`Shift+→`) that auto-selects the highest-level available stream protocol (HTTP, HTTP/2, TLS, QUIC, TCP, UDP, etc.), switches protocols (`P`), cycles direction (`D`) and ASCII/Hex Dump (`H`), searches in-stream (`/` + `n`/`N`), loads additional chunks (`L`) or exports the full stream to disk (`E`), and jumps to a line's underlying packet (`J` or double-click).
- **Live Capture, Save / Export & File Browser** — Interactive capture interface picker (`I`) with live traffic sparklines and BPF capture filter input, CLI capture-to-file (`-i ... -w <file>`), in-app Open File & Recent Files picker (`Ctrl+O`), Save All or Export Displayed packets (`Ctrl+S` / `W` to `.pcapng`, `.pcap`, `.gz`, `.zst`), and unsaved live-capture quit confirmation.
- **Dockable Panes, Themes & In-App Help** — `QmlTui.Dock` resizable/tabbable panes (`1/2/3`, `Z` zoom, `Alt+Arrows`, `Alt+R`, layout presets), Terminal Default, Wireshark Dark, and Wireshark Light themes with luminance-adapted packet coloring (`O` / `F2`), contextual clipboard copy (`Y` / `Ctrl+C`), native terminal selection toggle (`--no-mouse`), and a `?` keyboard shortcuts overlay.

## Quick Install

### Linux & macOS

```sh
curl -fsSL https://raw.githubusercontent.com/yosriayed/wireshark-tui/main/install.sh | sh
```

Installs a self-contained bundle to `~/.local/share/wireshark-tui` and symlinks `~/.local/bin/wstui` (no `sudo`, no system Qt required). Downloads are SHA-256 verified against `SHA256SUMS.txt`.

- Pin a version: `WIRESHARK_TUI_VERSION=v0.1.0 curl -fsSL ... | sh`
- Custom install dir: `WIRESHARK_TUI_INSTALL_DIR=/opt/wireshark-tui ...`
- Uninstall: `curl -fsSL https://raw.githubusercontent.com/yosriayed/wireshark-tui/main/install.sh | sh -s -- --uninstall`
- Manual install: download the `.tar.gz` and `SHA256SUMS.txt` directly from [GitHub Releases](https://github.com/yosriayed/wireshark-tui/releases).

### Windows

Prebuilt Windows bundles are not published yet; Windows currently requires [building from source](#building-from-source-out-of-tree) with CMake, Ninja, Qt 6.8+ (`Core`, `Qml`), and Wireshark's Windows dependencies. *(Install [Npcap](https://npcap.com/) on Windows for live packet capture.)*

### Live Capture Permissions (Optional)

Opening `.pcap` / `.pcapng` files works immediately without elevated privileges. For non-root live packet capture:

- **Linux:**
  ```sh
  sudo setcap cap_net_raw,cap_net_admin+eip ~/.local/share/wireshark-tui/bin/dumpcap
  ```
- **macOS:** install Wireshark's `ChmodBPF` package or run `sudo wstui`.

## Usage

```sh
# Open a capture file
wstui capture.pcapng
wstui -r http.pcap -Y "http"

# Interactive interface picker or direct live capture (optionally saving to disk)
wstui
wstui -i lo -f "port 53" -w dns.pcapng
```

See [wstui(1)](doc/wstui.adoc) for CLI flags and keyboard shortcuts.

## Building from Source (Out of Tree)

`wstui` is a standalone top-level CMake project that builds out-of-tree against an unmodified upstream Wireshark checkout (`>= 4.7`) using a CMake export hook (`cmake/wireshark-export.cmake`) — no `QtGui` or `QtWidgets` required. If the Wireshark checkout does not yet contain `ui/qt/models/CMakeLists.txt` ([wireshark/wireshark!28864](https://gitlab.com/wireshark/wireshark/-/merge_requests/28864)), the hook automatically copies the 8 core model files into a build-directory overlay and applies `patches/wireshark-qtcore-models.patch` there without touching your Wireshark source tree.

Prerequisites: CMake >= 3.22, Ninja, C17/C++17 compiler, Qt 6.8+ (`Core`, `Qml`; plus `Test` if tests are enabled), and Wireshark's core C dependencies (`glib2`, `libgcrypt`, `libpcap`, `pcre2`, `c-ares`, `libxml2`, etc.). `QmlTui` >= 0.6 and `QmlTui.Dock` >= 0.6 are auto-discovered via `find_package` or fetched via `FetchContent` at the pinned commits in `versions.env`.

```sh
# Configure & build directly with CMake (auto-discovers ../wireshark or
# third_party/wireshark, or clones Wireshark from versions.env)
cmake -S . -B build -G Ninja
cmake --build build

# Or use the convenience wrapper (also accepts a custom Wireshark path as $1)
./scripts/build.sh

# Run
./build/run/wstui capture.pcapng
```

### Testing

```sh
ctest --test-dir build -L "WiresharkTUI|Unit" --output-on-failure
```

- `tst_wstui_units` & `tst_wstui_integration` (`Unit` label): C++ `QTest` suites covering enums, `PacketBytesLayout`/`PacketBytesController`/`PacketBytesView`, `SettingsStore`, `TrafficTelemetry`, `ActivitySparkline`, `FilterSuggestionService`/`FilterSuggestionModel`, `FollowStreamModel` incremental append, `TuiProtoTreeModel` multi-tvb handling, `TuiPacketColorizer` caching, and `CaptureController` workflows with `QAbstractItemModelTester`.
- `wireshark_tui_models` (`WiresharkTUI` label): `unittest` harness comparing packet counts, display filters, raw frame bytes, protocol trees, stream detection, Follow Stream output, and incremental `--follow-worker` reloads against `tshark` via `wstui_harness`.
- `wireshark_tui_*` Runner scenarios (`WiresharkTUI` label): isolated headless `QmlTui::Runner` scenarios testing navigation & hex/ASCII byte lookup, Follow Stream (ASCII/Hex, multi-protocol switching, in-stream search, jump-to-packet), filter autocomplete & history, Find Packet & Go to Frame `#`, Field Actions, Open/Save/Overwrite dialogs, Help overlay, multi-buffer Packet Bytes tabs, and settings & `QmlTui.Dock` tiling.
- `wstui_demo` (`Demo` label): deterministically records a demo cast into the build directory (pass `-DWSTUI_DEMO_UPDATE_DOCS=ON` to overwrite `doc/assets/demo.cast` and `doc/assets/demo.gif`; requires [`agg`](https://github.com/asciinema/agg)):
  ```sh
  ctest --test-dir build -L Demo --output-on-failure
  ```
- **Code coverage** (Clang + `llvm-cov`, instruments only `wstui_core` and outputs HTML, `lcov.info`, `summary.md`, and `coverage.svg` under `<build>/coverage/`):
  ```sh
  cmake -S . -B build-coverage -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug -DWSTUI_ENABLE_COVERAGE=ON
  cmake --build build-coverage --target wstui_harness tst_wstui_units tst_wstui_integration
  cmake --build build-coverage --target coverage
  ```

### IDE Setup (Qt Creator, VS Code & CLion)

Open **`wireshark-tui`** directly — Wireshark is configured into a sub-build (`<build>/wireshark` by default) and imported via `Wireshark::TuiBridge`, so your IDE project tree, Git repository, `compile_commands.json` (`clangd`), `.qt/.qmlls.build.ini` (`qmlls`), targets, and CTest explorer stay focused on `wireshark-tui` only.

- **Qt Creator**: **File → Open File or Project…** → select `<wireshark-tui>/CMakeLists.txt` (or click **Import Build From…** → `<wireshark-tui>/build` if you already ran `./scripts/build.sh`). Under **Projects → Run**, check **Run in terminal** so `wstui` gets a TTY.
- **VS Code**: Open the `wireshark-tui` folder directly. CMake Tools, `clangd` (via `build/compile_commands.json`), `qmlls`, and Test Explorer work with default settings — no `cmake.sourceDirectory` override needed. Launch/debug interactive runs inside the integrated terminal (e.g. `"terminal": "integrated"` for CodeLLDB or `"console": "integratedTerminal"` for `cppdbg`).
- **CLion**: Open `<wireshark-tui>/CMakeLists.txt` as a CMake project.

**Useful CMake options for IDE development:**

- **Reuse an existing Wireshark build** (skip compiling Wireshark dissectors across kits/build dirs):
  `-DWIRESHARK_BUILD_DIR=/path/to/existing/wireshark-build`
- **Point at a specific Wireshark checkout or ref**:
  `-DWIRESHARK_SOURCE_DIR=/path/to/wireshark` (defaults to `../wireshark`, `third_party/wireshark`, or auto-cloning from `versions.env`), or override `-DWIRESHARK_GIT_TAG=<tag-or-sha>` when auto-fetching from upstream Wireshark (`>= 4.7`).
- **Actively editing Wireshark alongside `wstui`**: build the `wstui_wireshark_rebuild` target on demand, or set `-DWSTUI_ALWAYS_BUILD_WIRESHARK=ON`.

### Packaging a Self-Contained Release Tarball

```sh
./scripts/package.sh ../wireshark ./build-release ./dist v0.1.0
```

## Architecture

- **Clean library/binary separation**: `wstui_core` bundles the C++ engine, models, custom QML items, and `WiresharkTerminal` QML module; production `wstui` links zero `Qt6::Test` and zero `QmlTui::Runner` code; test-only `wstui_harness` adds `--inspect`/`--exercise`/`--benchmark` and `QmlTui::Runner` support.
- **Direct Wireshark core reuse, zero `QtGui`/`QtWidgets`**: Links `epan`, `wiretap`, `wsutil`, `capchild`/`dumpcap`, `file.c`, and Wireshark's pure-`Qt6::Core` `qtcore_models` (`PacketListModel`, `PacketListProxyModel`, `PacketListRecord`, `ProtoTreeModel`, `ProtoNode`, `FieldInformation`), paired with `TuiPacketColorizer` (RGB-cached color adaptation), `TuiProtoTreeModel`, `InterfaceListModel`, `FilterSuggestionModel`, `FollowStreamModel`, and virtualized `PacketBytesView`.
- **Process-isolated Follow Stream**: `FollowStreamService` spawns a cancellable `--follow-worker` subprocess using incremental `cf_open()` + `cf_continue_tail()` with bounded line previews so retapping large or live captures never blocks interactive UI.
- **Source layout (`src/`)**: Organized into `src/app/` (bootstrap, logging, `--follow-worker`), `src/core/` (`CaptureController`, shared enums), `src/runtime/` (Wireshark lifecycle & C callbacks), `src/models/` (Qt models & colorizer), `src/services/` (filter autocomplete, follow stream, live capture, settings, telemetry), `src/views/` (custom `qmltui::Item` views), and `src/qml/` (`components/`, `panes/`, `popups/`, `themes/`).
- **QML scene graph (`src/qml/`)**: Resizable, dockable 3-pane `QmlTui.Dock` workspace (`PacketListPane`, `PacketDetailsPane`, `PacketBytesPane`) with shared 1-cell junction borders, pane zoom, keyboard/mouse split resizing, drag-and-drop docking/tabbing, schema-v1 settings persistence (`tui_settings.ini`), display filter autocomplete, interface picker with live sparklines, and modal Follow Stream / Settings popups.

## License

Licensed under the [GPL-2.0-or-later](LICENSE) (combined with Qt 6 under LGPL-3.0 / GPL-3.0).
