// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import WiresharkTerminal

Base {
    themeId: Wstui.ThemeId.WiresharkLight
    name: qsTr("Wireshark Light")
    shortName: qsTr("WS Light")
    description: qsTr("Wireshark Light: Clean desktop GUI appearance with classic Tango blue.")

    bg: "#f8f9fa"
    divLine: "#d3d7cf"
    border: "#888a85"
    borderFocus: "#204a87"
    boxHeader: "#204a87"
    title: "#112347"
    hiFg: "#204a87"
    selectedBg: "#3072cc"
    selectedFg: "#ffffff"
    accentAmber: "#c47000"
    accentGreen: "#296700"
    accentRed: "#cc0000"
    accentCyan: "#204a87"
    accentPurple: "#75507b"
    textPrimary: "#111827"
    textSecondary: "#4b5563"
    textDim: "#6b7280"
}
