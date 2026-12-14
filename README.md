# Wireshark TUI (`wstui`)

A retained-mode terminal UI frontend for Wireshark built with Qt 6 (`Core`, `Qml`) and [QmlTui](https://github.com/qmltui/qmltui) — reusing Wireshark's real dissection engine (`epan`, `wiretap`, `dumpcap`) and core Qt item models (`PacketListModel`, `PacketListProxyModel`, `ProtoTreeModel`) without linking `QtGui`, `QtWidgets`, or requiring an X11/Wayland display server.

![Wireshark TUI demo](doc/assets/demo.gif)

## Quick Install

### Linux & macOS

```sh
curl -fsSL https://raw.githubusercontent.com/yosriayed/wireshark-tui/main/install.sh | sh
```

Installs a self-contained bundle to `~/.local/share/wireshark-tui` and symlinks `~/.local/bin/wstui` (no `sudo`, no system Qt required).

- Pin a version: `WIRESHARK_TUI_VERSION=v0.1.0 curl -fsSL ... | sh`
- Custom install dir: `WIRESHARK_TUI_INSTALL_DIR=/opt/wireshark-tui ...`
- Uninstall: `curl -fsSL https://raw.githubusercontent.com/yosriayed/wireshark-tui/main/install.sh | sh -s -- --uninstall`
- Manual install: download the `.tar.gz` and `SHA256SUMS.txt` directly from [GitHub Releases](https://github.com/yosriayed/wireshark-tui/releases).

### Windows (PowerShell)

```powershell
irm https://raw.githubusercontent.com/yosriayed/wireshark-tui/main/install.ps1 | iex
```

*(Install [Npcap](https://npcap.com/) on Windows if you want live packet capture.)*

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

# Interactive interface picker or direct live capture
wstui
wstui -i lo -f "port 53"
```

See [wstui(1)](doc/wstui.adoc) for CLI flags and keyboard shortcuts.

## Building from Source (Out of Tree)

`wstui` builds against an **unmodified** Wireshark source tree (requiring the `qtcore_models` branch/commit) using a zero-patch CMake hook (`cmake/wireshark-hook.cmake`) — no `QtGui` or `QtWidgets` required.

Prerequisites: CMake >= 3.22, Ninja, C17/C++17 compiler, Qt 6.8+ (`Core`, `Qml`; plus `Test` if tests are enabled), and Wireshark's core C dependencies (`glib2`, `libgcrypt`, `libpcap`, `pcre2`, `c-ares`, `libxml2`, etc.). `QmlTui` >= 0.6 and `QmlTui.Dock` >= 0.6 are auto-discovered via `find_package` or fetched via `FetchContent`.

```sh
# 1. Clone Wireshark (qt-core-models branch until merged upstream)
git clone --depth 1 -b qt-core-models https://gitlab.com/yosri.hadjayed/wireshark.git ../wireshark

# 2. Build headless (wstui, tshark, dumpcap)
./scripts/build.sh ../wireshark ./build

# 3. Run
./build/run/wstui ../wireshark/test/captures/dhcp.pcap
```

### Testing

```sh
ctest --test-dir build/wireshark-tui --output-on-failure
```

- `wireshark_tui_models`: compares packet counts, display filters, raw frame bytes, protocol trees, stream detection, and Follow Stream output against `tshark`, runs `QAbstractItemModelTester`, and verifies 100k-packet non-blocking stream cancellation.
- `wireshark_tui_workflow`: drives keyboard, mouse, resize, filter autocomplete, Follow Stream, and settings workflows headlessly through `QmlTui::Runner`.
- `wstui_demo` (`Demo` label): deterministically regenerates `doc/assets/demo.cast` and `doc/assets/demo.gif` (requires [`agg`](https://github.com/asciinema/agg)):
  ```sh
  ctest --test-dir build/wireshark-tui -L Demo --output-on-failure
  ```

### Packaging a Self-Contained Release Tarball

```sh
./scripts/package.sh ../wireshark ./build-release ./dist v0.1.0
```

## Architecture

- **Direct Wireshark core reuse, zero `QtGui`/`QtWidgets`**: Links `epan`, `wiretap`, `wsutil`, `capchild`/`dumpcap`, `file.c`, and Wireshark's pure-`Qt6::Core` `qtcore_models` (`PacketListModel`, `PacketListProxyModel`, `PacketListRecord`, `ProtoTreeModel`, `ProtoNode`, `FieldInformation`), paired with thin TUI adapters (`TuiPacketColorizer` and `TuiProtoTreeModel`).
- **Process-isolated Follow Stream**: `FollowStreamService` spawns a cancellable `--follow-worker` subprocess with bounded line previews so retapping large captures never blocks interactive UI.
- **Terminal-adapted coloring**: Converts Wireshark coloring rules into `dark` (luminance-adapted), `text`, `classic`, or `off` modes.
- **QML scene graph (`qml/`)**: Resizable, dockable 3-pane `QmlTui.Dock` workspace (`Packet List`, `Packet Details`, `Packet Bytes`) with shared 1-cell junction borders, pane zoom, keyboard/mouse split resizing, drag-and-drop docking/tabbing, layout presets & persistence (`tui_settings.ini`), display filter autocomplete, interface picker with live sparklines, and Follow Stream / Settings modals.

## License

Licensed under the [GPL-2.0-or-later](LICENSE) (combined with Qt 6 under LGPL-3.0 / GPL-3.0).
