// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    property string text: ""
    property bool selected: false
    property color inactiveColor: Theme.textDim
    property bool boldWhenInactive: false
    property int horizontalPadding: 1
    property bool deferClick: false

    signal clicked

    implicitWidth: pillText.implicitWidth + (root.horizontalPadding * 2)
    implicitHeight: 1
    width: implicitWidth
    height: 1

    Rectangle {
        anchors.fill: parent
        color: root.selected ? Theme.selectedBg : "transparent"
    }

    Text {
        id: pillText
        anchors.centerIn: parent
        text: root.text
        textFormat: Text.PlainText
        color: root.selected ? Theme.selectedFg : root.inactiveColor
        bold: root.selected || root.boldWhenInactive
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            if (root.deferClick) {
                Qt.callLater(root.clicked);
            } else {
                root.clicked();
            }
        }
    }
}
