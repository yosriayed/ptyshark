// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

QtObject {
    property int themeId: Wstui.ThemeId.WiresharkDark
    property string name: ""
    property string shortName: ""
    property string description: ""

    property color bg: "default"
    property color divLine: "transparent"
    property color border: "transparent"
    property color borderFocus: "transparent"
    property color boxHeader: "transparent"
    property color title: "transparent"
    property color hiFg: "transparent"
    property color selectedBg: "transparent"
    property color selectedFg: "transparent"
    property color accentAmber: "transparent"
    property color accentGreen: "transparent"
    property color accentRed: "transparent"
    property color accentCyan: "transparent"
    property color accentPurple: "transparent"
    property color textPrimary: "transparent"
    property color textSecondary: "transparent"
    property color textDim: "transparent"
    property color bytesFieldFg: "transparent"
    property color bytesFieldBg: "transparent"
    property color bytesSelectedFg: "transparent"
    property color bytesSelectedBg: "transparent"
    property color sparkLow: "transparent"
    property color sparkMedium: "transparent"
    property color sparkElevated: "transparent"
    property color sparkHigh: "transparent"
    property color sparkCritical: "transparent"
}
