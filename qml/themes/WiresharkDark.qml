// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import WiresharkTerminal

Base {
    themeId: Wstui.ThemeId.WiresharkDark
    name: qsTr("Wireshark Dark")
    shortName: qsTr("WS Dark")
    description: qsTr("Wireshark Dark: Slate navy surface with official Tango accents.")

    bg: "#181d26"
    divLine: "#2c3545"
    border: "#3c495e"
    borderFocus: "#5b9ee6"
    boxHeader: "#3c495e"
    title: "#e6edf5"
    hiFg: "#5b9ee6"
    selectedBg: "#2a4068"
    selectedFg: "#ffffff"
    accentAmber: "#fcaf3e"
    accentGreen: "#8ae234"
    accentRed: "#ef2929"
    accentCyan: "#729fcf"
    accentPurple: "#ad7fa8"
    textPrimary: "#e6edf5"
    textSecondary: "#9ab0cc"
    textDim: "#586a82"
}
