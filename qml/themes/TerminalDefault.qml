// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import WiresharkTerminal

Base {
    themeId: Wstui.ThemeId.Terminal
    name: qsTr("Terminal Default")
    shortName: qsTr("Terminal")
    description: qsTr("Adapts seamlessly to your native terminal background and palette.")

    bg: "transparent"
    divLine: "gray"
    border: "gray"
    borderFocus: "cyan"
    boxHeader: "blue"
    title: "default"
    hiFg: "cyan"
    selectedBg: "blue"
    selectedFg: "white"
    accentAmber: "yellow"
    accentGreen: "green"
    accentRed: "red"
    accentCyan: "cyan"
    accentPurple: "magenta"
    textPrimary: "default"
    textSecondary: "default"
    textDim: "gray"
    bytesFieldBg: "transparent"
    bytesFieldFg: "cyan"
    bytesSelectedBg: "transparent"
    bytesSelectedFg: "yellow"
}
