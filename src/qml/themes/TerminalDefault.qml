// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import WiresharkTerminal

Base {
    themeId: Wstui.ThemeId.Terminal
    name: qsTr("Terminal Default")
    shortName: qsTr("Terminal")
    description: qsTr("Adapts seamlessly to your native terminal background and palette.")

    bg: "default"
    divLine: "ansi:brightblack"
    border: "ansi:brightblack"
    borderFocus: "ansi:cyan"
    boxHeader: "ansi:blue"
    title: "default"
    hiFg: "ansi:cyan"
    selectedBg: "ansi:blue"
    selectedFg: "ansi:brightwhite"
    accentAmber: "ansi:yellow"
    accentGreen: "ansi:green"
    accentRed: "ansi:red"
    accentCyan: "ansi:cyan"
    accentPurple: "ansi:magenta"
    textPrimary: "default"
    textSecondary: "default"
    textDim: "ansi:brightblack"
    bytesFieldBg: "transparent"
    bytesFieldFg: "ansi:cyan"
    bytesSelectedBg: "transparent"
    bytesSelectedFg: "ansi:yellow"
    sparkLow: "ansi:green"
    sparkMedium: "ansi:cyan"
    sparkElevated: "ansi:yellow"
    sparkHigh: "ansi:brightyellow"
    sparkCritical: "ansi:red"
}
