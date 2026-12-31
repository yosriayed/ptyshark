// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import Ptyshark

Base {
    themeId: Ptyshark.ThemeId.Terminal
    name: qsTr("Terminal Default")
    shortName: qsTr("Terminal")
    description: qsTr("Adapts to your native terminal bg and palette.")

    bg: "default"
    chromeBg: "transparent"
    barBg: "transparent"
    popupBg: "default"
    activeHeaderBg: "transparent"
    divLine: "ansi:brightblack"
    borderFocus: "ansi:cyan"
    title: "default"
    hiFg: "ansi:cyan"
    selectedBg: "ansi:blue"
    selectedFg: "ansi:brightwhite"
    inactiveSelectedBg: "transparent"
    inactiveSelectedFg: "ansi:cyan"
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
    searchMatchBg: "transparent"
    searchMatchFg: "ansi:cyan"
    searchCurrentBg: "transparent"
    searchCurrentFg: "ansi:yellow"
    sparkLow: "ansi:green"
    sparkMedium: "ansi:cyan"
    sparkElevated: "ansi:yellow"
    sparkHigh: "ansi:brightyellow"
    sparkCritical: "ansi:red"
}
