// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import Ptyshark

Base {
    themeId: Ptyshark.ThemeId.WiresharkDark
    name: qsTr("Wireshark Dark")
    shortName: qsTr("WS Dark")
    description: qsTr("Deep navy dark theme with crisp blue accents.")

    bg: "#161b22"
    chromeBg: "#1e2631"
    barBg: "#1a2029"
    popupBg: "#202936"
    activeHeaderBg: "#1d3048"
    divLine: "#30363d"
    borderFocus: "#4a90d9"
    title: "#e6edf3"
    hiFg: "#79c0ff"
    selectedBg: "#1f4b82"
    selectedFg: "#ffffff"
    inactiveSelectedBg: "#252f3d"
    inactiveSelectedFg: "#e6edf3"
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
    searchMatchBg: "#2b4263"
    searchMatchFg: "#e6edf3"
    searchCurrentBg: "#f0b429"
    searchCurrentFg: "#0d1117"
    sparkLow: "#3fb950"
    sparkMedium: "#58a6ff"
    sparkElevated: "#f0b429"
    sparkHigh: "#ff9e64"
    sparkCritical: "#f85149"
}
