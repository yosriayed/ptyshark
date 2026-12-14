// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import WiresharkTerminal

Base {
    themeId: Wstui.ThemeId.Terminal
    name: qsTr("Terminal Default")
    shortName: qsTr("Terminal")
    description: qsTr("Terminal Default: Uses host terminal emulator native colors.")
}
