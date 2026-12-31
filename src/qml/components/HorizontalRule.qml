// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QmlTui
import Ptyshark

Item {
    id: root

    property color color: Theme.divLine
    property bool blank: false

    implicitWidth: 0
    implicitHeight: 1
    height: visible ? 1 : 0
    clip: true

    Text {
        anchors.fill: parent
        text: root.blank ? "" : "─".repeat(Math.max(1, root.width))
        textFormat: Text.PlainText
        color: root.color
    }
}
