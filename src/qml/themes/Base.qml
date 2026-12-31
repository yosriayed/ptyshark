// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui

QtObject {
    required property int themeId
    property string name: ""
    property string shortName: ""
    property string description: ""

    property color bg: "default"
    property color chromeBg: "transparent"
    property color barBg: "transparent"
    property color popupBg: "default"
    property color activeHeaderBg: "transparent"
    property color divLine: "transparent"
    property color borderFocus: "transparent"
    property color title: "transparent"
    property color hiFg: "transparent"
    property color selectedBg: "transparent"
    property color selectedFg: "transparent"
    property color inactiveSelectedBg: "transparent"
    property color inactiveSelectedFg: "transparent"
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
    property color searchMatchBg: "transparent"
    property color searchMatchFg: "transparent"
    property color searchCurrentBg: "transparent"
    property color searchCurrentFg: "transparent"
    property color sparkLow: "transparent"
    property color sparkMedium: "transparent"
    property color sparkElevated: "transparent"
    property color sparkHigh: "transparent"
    property color sparkCritical: "transparent"
}
