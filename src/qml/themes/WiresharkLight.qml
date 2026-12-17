// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import Ptyshark

Base {
    themeId: Ptyshark.ThemeId.WiresharkLight
    name: qsTr("Wireshark Light")
    shortName: qsTr("WS Light")
    description: qsTr("High-contrast light theme for bright terminals.")

    bg: "#ffffff"
    chromeBg: "#eaeef2"
    barBg: "#f6f8fa"
    popupBg: "#f3f6fa"
    activeHeaderBg: "#ddf0ff"
    divLine: "#d0d7de"
    border: "#b8c4d0"
    borderFocus: "#1679a7"
    boxHeader: "#1679a7"
    title: "#1f2328"
    hiFg: "#0969da"
    selectedBg: "#cce5ff"
    selectedFg: "#0a3069"
    inactiveSelectedBg: "#e6ecf2"
    inactiveSelectedFg: "#1f2328"
    accentAmber: "#9a6700"
    accentGreen: "#1a7f37"
    accentRed: "#cf222e"
    accentCyan: "#1679a7"
    accentPurple: "#8250df"
    textPrimary: "#1f2328"
    textSecondary: "#424a53"
    textDim: "#6e7781"
    bytesFieldBg: "#d4e4fc"
    bytesFieldFg: "#112347"
    bytesSelectedBg: "#3072cc"
    bytesSelectedFg: "#ffffff"
    sparkLow: "#1a7f37"
    sparkMedium: "#0969da"
    sparkElevated: "#9a6700"
    sparkHigh: "#bc4c00"
    sparkCritical: "#cf222e"
}
