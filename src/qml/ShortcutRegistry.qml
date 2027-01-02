// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
pragma Singleton

import QtQml

QtObject {
    // Canonical keyboard shortcut catalog shared by HelpPopup and UI hints.
    readonly property var helpRows: [
        {
            isHeader: true,
            key: "",
            desc: qsTr("Navigation & Panes")
        },
        {
            isHeader: false,
            key: "Tab / Shift+Tab",
            desc: qsTr("Cycle focus across visible panes")
        },
        {
            isHeader: false,
            key: "1 / 2 / 3",
            desc: qsTr("Collapse/restore Packet List, Details, or Bytes pane")
        },
        {
            isHeader: false,
            key: "Z / Alt+Z",
            desc: qsTr("Zoom (maximize) or restore active pane")
        },
        {
            isHeader: false,
            key: "Y / Ctrl+C",
            desc: qsTr("Copy active selection (summary, field, hex, stream)")
        },
        {
            isHeader: false,
            key: "O / F2",
            desc: qsTr("Open Theme, Coloring, and Layout Settings")
        },
        {
            isHeader: false,
            key: "Esc",
            desc: qsTr("Cancel long operation, close popup/bar, or clear filter")
        },
        {
            isHeader: false,
            key: "? / Q",
            desc: qsTr("Toggle this Help overlay / Quit ptyshark")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Packet List: Sort, Mark & Ignore")
        },
        {
            isHeader: false,
            key: "Header Click / >",
            desc: qsTr("Sort Packet List by column (or cycle sort column)")
        },
        {
            isHeader: false,
            key: "< / =",
            desc: qsTr("Flip sort order (Asc/Desc) / Reset default frame order")
        },
        {
            isHeader: false,
            key: "M / Ctrl+M",
            desc: qsTr("Mark or unmark selected packet")
        },
        {
            isHeader: false,
            key: "X / Ctrl+D",
            desc: qsTr("Ignore or unignore selected packet")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Dock & Layout")
        },
        {
            isHeader: false,
            key: "Alt+Arrows",
            desc: qsTr("Move focus to neighboring pane")
        },
        {
            isHeader: false,
            key: "Alt+Shift+Arrows",
            desc: qsTr("Swap active pane with neighbor")
        },
        {
            isHeader: false,
            key: "Alt+[ / Alt+]",
            desc: qsTr("Cycle tabs inside a tabbed pane group")
        },
        {
            isHeader: false,
            key: "Alt+R",
            desc: qsTr("Keyboard resize mode (Arrows/HJKL, Enter/Esc done)")
        },
        {
            isHeader: false,
            key: "Alt+= / Alt+0",
            desc: qsTr("Balance split ratios / Reset layout to Auto")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Display Filter, Find & Go To")
        },
        {
            isHeader: false,
            key: "/",
            desc: qsTr("Focus Display Filter bar (validation & autocomplete)")
        },
        {
            isHeader: false,
            key: "↑↓ / Ctrl+P,N",
            desc: qsTr("Recall Display Filter history in Filter Bar")
        },
        {
            isHeader: false,
            key: "C / Left / Esc",
            desc: qsTr("Clear active display filter (Left in Packet List)")
        },
        {
            isHeader: false,
            key: "Ctrl+F",
            desc: qsTr("Find Packet bar (Alt+M/Tab Mode, Alt+S Scope, Alt+C)")
        },
        {
            isHeader: false,
            key: "Enter / Shift+Enter",
            desc: qsTr("Find next / previous match in Find Packet bar")
        },
        {
            isHeader: false,
            key: "n / N",
            desc: qsTr("Jump to next / previous Find match")
        },
        {
            isHeader: false,
            key: "Ctrl+G / :",
            desc: qsTr("Go to Frame #")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Packet Details & Multi-Buffer Bytes")
        },
        {
            isHeader: false,
            key: "A / Enter",
            desc: qsTr("Field Actions (Apply/Prepare Filter, Copy Expr/Value)")
        },
        {
            isHeader: false,
            key: "[ / ]",
            desc: qsTr("Switch Packet Bytes tab (Packet/Decompressed)")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Follow Stream")
        },
        {
            isHeader: false,
            key: "Right / Shift+Right",
            desc: qsTr("Filter by packet stream / Open Follow Stream dialog")
        },
        {
            isHeader: false,
            key: "P / D / H",
            desc: qsTr("Cycle Protocol (HTTP/TLS/TCP) / Direction / ASCII-Hex")
        },
        {
            isHeader: false,
            key: "/  then  n / N",
            desc: qsTr("Search inside stream and step matches")
        },
        {
            isHeader: false,
            key: "E / L",
            desc: qsTr("Export full stream to file / Load +5,000 more lines")
        },
        {
            isHeader: false,
            key: "J / Double-Click",
            desc: qsTr("Jump to stream line's underlying packet #")
        },
        {
            isHeader: false,
            key: "← / → / [ / ]",
            desc: qsTr("Prev/Next stream (Enter applies filter & closes)")
        },
        {
            isHeader: false,
            key: ", / .",
            desc: qsTr("Previous / next sub-stream (HTTP/2, QUIC)")
        },
        {
            isHeader: false,
            key: "Y / Shift+Y / Ctrl+A",
            desc: qsTr("Copy stream or selection / current line / select all")
        },
        {
            isHeader: false,
            key: "Shift+↑↓ / M",
            desc: qsTr("Extend line selection / toggle native vs app mouse")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Capture & Files")
        },
        {
            isHeader: false,
            key: "Ctrl+O",
            desc: qsTr("Open capture file / Recent files")
        },
        {
            isHeader: false,
            key: "Ctrl+S / W",
            desc: qsTr("Save all packets or Export displayed packets")
        },
        {
            isHeader: false,
            key: "I / S / Ctrl+E",
            desc: qsTr("Interface picker / Start, stop, or restart live capture")
        },
        {
            isHeader: false,
            key: "F / G",
            desc: qsTr("Toggle live auto-scroll / Jump to newest packet")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Command Wrapper (--run / --shell)")
        },
        {
            isHeader: false,
            key: "4 / Alt+4",
            desc: qsTr("Collapse/restore Process or Terminal pane")
        },
        {
            isHeader: false,
            key: "Shift+Tab / Alt+↑",
            desc: qsTr("Leave running terminal pane back to Packet List (also Ctrl+\\)")
        },
        {
            isHeader: false,
            key: "R / P",
            desc: qsTr("Re-run wrapped command / Toggle PID-only vs All filter")
        },
        {
            isHeader: false,
            key: "Ctrl+K (Save)",
            desc: qsTr("Toggle embedding TLS decryption secrets (DSB) in .pcapng")
        }
    ]
}
