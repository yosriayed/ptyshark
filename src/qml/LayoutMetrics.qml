// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
pragma Singleton

import QtQml

QtObject {
    readonly property int minTerminalWidth: 80
    readonly property int minTerminalHeight: 24
    readonly property int wideLayoutWidth: 148

    readonly property int headerCompactWidth: 95
    readonly property int headerFullWidth: 115

    readonly property int suggestionsBadgeWidth: 55

    readonly property int bottomBarClearWidth: 85

    readonly property int followHeaderClientWidth: 55
    readonly property int followHeaderServerWidth: 70
    readonly property int followHeaderTotalWidth: 85
}
