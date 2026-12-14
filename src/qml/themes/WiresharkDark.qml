// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import WiresharkTerminal

Base {
    themeId: Wstui.ThemeId.WiresharkDark
    name: qsTr("Wireshark Dark")
    shortName: qsTr("WS Dark")
    description: qsTr("Signature Wireshark deep navy dark theme with crisp blue accents.")

    bg: "#161b22"
    divLine: "#30363d"
    border: "#2d4059"
    borderFocus: "#4a90d9"
    boxHeader: "#4a90d9"
    title: "#e6edf3"
    hiFg: "#79c0ff"
    selectedBg: "#1f4b82"
    selectedFg: "#ffffff"
    accentAmber: "#f0b429"
    accentGreen: "#3fb950"
    accentRed: "#f85149"
    accentCyan: "#58a6ff"
    accentPurple: "#bc8cff"
    textPrimary: "#e6edf3"
    textSecondary: "#c9d1d9"
    textDim: "#8b949e"
    bytesFieldBg: "#2a4068"
    bytesFieldFg: "#e6edf5"
    bytesSelectedBg: "#5b9ee6"
    bytesSelectedFg: "#0a1828"
    sparkLow: "#3fb950"
    sparkMedium: "#58a6ff"
    sparkElevated: "#f0b429"
    sparkHigh: "#ff9e64"
    sparkCritical: "#f85149"
}
