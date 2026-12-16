// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    property string leftText: ""
    property color leftColor: Theme.textDim
    property string rightText: ""
    property color rightColor: Theme.hiFg
    property bool rightBold: false
    property bool modalActive: false

    implicitHeight: 1

    Rectangle {
        anchors.fill: parent
        color: Theme.chromeBg
    }

    RowLayout {
        visible: !root.modalActive
        anchors {
            fill: parent
            leftMargin: Theme.hasSurfaceChrome ? 1 : 0
            rightMargin: Theme.hasSurfaceChrome ? 1 : 0
        }
        spacing: 1

        Text {
            visible: !Theme.hasSurfaceChrome
            Layout.preferredWidth: 1
            Layout.minimumWidth: 1
            text: "─"
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            visible: root.leftText.length > 0
            Layout.fillWidth: Theme.hasSurfaceChrome
            Layout.preferredWidth: Theme.hasSurfaceChrome ? 0 : implicitWidth
            Layout.maximumWidth: Theme.hasSurfaceChrome ? Math.max(1, root.width) : Math.max(10, root.width - (root.rightText.length > 0 ? root.rightText.length + 7 : 4))
            clip: true
            text: root.leftText
            textFormat: Text.PlainText
            color: root.leftColor
        }

        Text {
            visible: !Theme.hasSurfaceChrome
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            clip: true
            text: "─".repeat(Math.max(0, width))
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            visible: root.rightText.length > 0
            Layout.minimumWidth: visible ? implicitWidth : 0
            text: root.rightText
            textFormat: Text.PlainText
            color: root.rightColor
            bold: root.rightBold
        }

        Text {
            visible: !Theme.hasSurfaceChrome
            Layout.preferredWidth: 1
            Layout.minimumWidth: 1
            text: "─"
            textFormat: Text.PlainText
            color: Theme.divLine
        }
    }
}
