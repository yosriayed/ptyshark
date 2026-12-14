// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

QtObject {
    id: root

    property int themeId: Wstui.ThemeId.WiresharkDark
    property string name: ""
    property string shortName: ""
    property string description: ""

    // Default palette values (fallback to terminal ANSI defaults)
    property color bg: "default"
    property color divLine: "ansi:darkgray"
    property color border: "ansi:darkgray"
    property color borderFocus: "ansi:brightcyan"
    property color boxHeader: "ansi:darkblue"
    property color title: "ansi:brightwhite"
    property color hiFg: "ansi:brightred"
    property color selectedBg: "ansi:darkgray"
    property color selectedFg: "ansi:brightwhite"
    property color accentAmber: "ansi:brightyellow"
    property color accentGreen: "ansi:brightgreen"
    property color accentRed: "ansi:brightred"
    property color accentCyan: "ansi:brightcyan"
    property color accentPurple: "ansi:brightmagenta"
    property color textPrimary: "default"
    property color textSecondary: "ansi:lightgray"
    property color textDim: "ansi:darkgray"
}
