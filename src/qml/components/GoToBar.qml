// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    required property PacketSearchController search
    required property int totalCount
    property bool isOpen: false

    readonly property bool isInputActive: root.isOpen && gotoInput.activeFocus

    signal closed

    function openGoTo(): void {
        root.isOpen = true;
        gotoInput.text = "";
        gotoInput.focus = true;
    }

    function closeGoTo(): void {
        root.isOpen = false;
        gotoInput.focus = false;
        root.closed();
    }

    function submitGoTo(): void {
        const trimmed = gotoInput.text.trim();
        if (trimmed.length === 0) {
            root.closeGoTo();
            return;
        }
        const parsed = parseInt(trimmed, 10);
        if (isNaN(parsed) || String(parsed) !== trimmed) {
            return;
        }
        root.search.goToFrame(parsed);
        root.closeGoTo();
    }

    visible: root.isOpen
    implicitHeight: visible ? 1 : 0

    Rectangle {
        anchors.fill: parent
        color: Theme.barBg
    }

    Text {
        anchors {
            left: parent.left
            top: parent.top
        }
        text: "▌"
        textFormat: Text.PlainText
        color: Theme.borderFocus
    }

    RowLayout {
        anchors {
            fill: parent
            leftMargin: 1
            rightMargin: 1
        }
        spacing: 1

        Text {
            Layout.minimumWidth: implicitWidth
            text: qsTr("Go to Frame")
            textFormat: Text.PlainText
            color: Theme.accentCyan
            bold: true
        }

        Text {
            Layout.minimumWidth: implicitWidth
            text: qsTr("#")
            textFormat: Text.PlainText
            color: Theme.accentAmber
            bold: true
        }

        TextInput {
            id: gotoInput
            objectName: "gotoInput"
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            Layout.minimumWidth: 10
            Layout.preferredHeight: 1
            color: Theme.title
            cursorVisible: true
            placeholderText: root.totalCount > 0 ? qsTr("1..%1").arg(root.totalCount) : qsTr("Frame number")

            Keys.onPressed: event => {
                if (event.key === Qt.Key_Escape) {
                    root.closeGoTo();
                    event.accepted = true;
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    root.submitGoTo();
                    event.accepted = true;
                }
            }
        }

        Text {
            text: qsTr("[Enter] Jump  [Esc] Cancel")
            textFormat: Text.PlainText
            color: Theme.textDim
        }
    }
}
