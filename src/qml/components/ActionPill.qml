// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Item {
    id: root

    property string keyText: ""
    property string labelText: ""
    property color keyColor: Theme.accentAmber
    property color labelColor: Theme.textDim
    property bool labelBold: false
    property bool deferActivation: false

    signal activated

    implicitWidth: pillRow.implicitWidth
    implicitHeight: 1
    width: pillRow.implicitWidth
    height: 1

    Row {
        id: pillRow
        spacing: 1

        Text {
            text: root.keyText
            textFormat: Text.PlainText
            color: root.keyColor
            bold: true
        }

        Text {
            visible: root.labelText.length > 0
            text: root.labelText
            textFormat: Text.PlainText
            color: root.labelColor
            bold: root.labelBold
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            if (root.deferActivation) {
                Qt.callLater(root.activated);
            } else {
                root.activated();
            }
        }
    }
}
