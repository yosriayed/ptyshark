// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
import QtQml

QtObject {
    id: root

    property string themeId: ""
    property string name: ""
    property string shortName: ""
    property string description: ""

    // Default palette values (fallback to terminal ANSI defaults)
    property string bg: "default"
    property string divLine: "ansi:darkgray"
    property string border: "ansi:darkgray"
    property string borderFocus: "ansi:brightcyan"
    property string boxHeader: "ansi:darkblue"
    property string title: "ansi:brightwhite"
    property string hiFg: "ansi:brightred"
    property string selectedBg: "ansi:darkgray"
    property string selectedFg: "ansi:brightwhite"
    property string accentAmber: "ansi:brightyellow"
    property string accentGreen: "ansi:brightgreen"
    property string accentRed: "ansi:brightred"
    property string accentCyan: "ansi:brightcyan"
    property string accentPurple: "ansi:brightmagenta"
    property string textPrimary: "default"
    property string textSecondary: "ansi:lightgray"
    property string textDim: "ansi:darkgray"
}
