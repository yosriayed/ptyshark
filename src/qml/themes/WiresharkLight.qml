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
    borderFocus: "#0969a2"
    title: "#1f2328"
    hiFg: "#0969da"
    selectedBg: "#cce5ff"
    selectedFg: "#0a3069"
    inactiveSelectedBg: "#e6ecf2"
    inactiveSelectedFg: "#1f2328"
    accentAmber: "#7d4e00"
    accentGreen: "#116329"
    accentRed: "#cf222e"
    accentCyan: "#0969a2"
    accentPurple: "#8250df"
    textPrimary: "#1f2328"
    textSecondary: "#424a53"
    textDim: "#57606a"
    bytesFieldBg: "#d4e4fc"
    bytesFieldFg: "#112347"
    bytesSelectedBg: "#3072cc"
    bytesSelectedFg: "#ffffff"
    searchMatchBg: "#fff0a6"
    searchMatchFg: "#1f2328"
    searchCurrentBg: "#0969da"
    searchCurrentFg: "#ffffff"
    sparkLow: "#116329"
    sparkMedium: "#0969da"
    sparkElevated: "#7d4e00"
    sparkHigh: "#bc4c00"
    sparkCritical: "#cf222e"
}
