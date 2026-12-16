// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Box {
    id: root

    required property PacketSearchController search
    property bool isOpen: false

    readonly property bool isInputActive: root.isOpen && findInput.activeFocus

    signal closed

    function openFind(): void {
        root.isOpen = true;
        if (findInput.text.length === 0 && root.search.lastQuery.length > 0) {
            findInput.text = root.search.lastQuery;
        }
        findInput.focus = true;
        findInput.selectAll();
    }

    function closeFind(): void {
        root.isOpen = false;
        findInput.focus = false;
        root.closed();
    }

    function triggerFind(forward: bool): void {
        root.search.find(findInput.text, forward);
    }

    visible: root.isOpen
    implicitHeight: visible ? 3 : 0
    active: root.isOpen
    borderColor: !root.search.lastMatchFound && root.search.hasLastSearch ? Theme.accentRed : Theme.borderFocus
    heading: qsTr("Find Packet")
    headingColor: Theme.accentCyan
    badge: {
        const modeName = root.search.mode === Ptyshark.FindMode.DisplayFilter ? qsTr("Filter") : (root.search.mode === Ptyshark.FindMode.String ? qsTr("String") : qsTr("Hex"));
        if (root.search.mode === Ptyshark.FindMode.String) {
            const scopeName = root.search.scope === Ptyshark.FindScope.PacketDetails ? qsTr("Details") : (root.search.scope === Ptyshark.FindScope.PacketList ? qsTr("List") : qsTr("Bytes"));
            return "[" + modeName + ":" + scopeName + (root.search.caseSensitive ? " Aa]" : "]");
        }
        return "[" + modeName + "]";
    }
    badgeColor: Theme.accentAmber
    trailingTitle: qsTr("[Enter] Next  [⇧Enter] Prev  [Alt+M] Mode  [Esc] Close")
    trailingTitleColor: Theme.textDim

    RowLayout {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            leftMargin: 1
            rightMargin: 1
        }
        height: 1
        spacing: 1

        // Mode toggle pill
        Item {
            implicitWidth: modeText.implicitWidth + 2
            implicitHeight: 1
            Layout.minimumWidth: implicitWidth
            Layout.preferredHeight: 1

            Rectangle {
                anchors.fill: parent
                color: Theme.selectedBg
            }
            Text {
                id: modeText
                anchors.centerIn: parent
                text: root.search.mode === Ptyshark.FindMode.DisplayFilter ? qsTr("Filter") : (root.search.mode === Ptyshark.FindMode.String ? qsTr("String") : qsTr("Hex"))
                textFormat: Text.PlainText
                color: Theme.selectedFg
                bold: true
            }
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    root.search.nextMode();
                    findInput.focus = true;
                }
            }
        }

        // Scope pill (String mode only)
        Item {
            visible: root.search.mode === Ptyshark.FindMode.String
            implicitWidth: scopeText.implicitWidth + 2
            implicitHeight: 1
            Layout.minimumWidth: visible ? implicitWidth : 0
            Layout.preferredHeight: 1

            Rectangle {
                anchors.fill: parent
                color: Theme.bg
            }
            Text {
                id: scopeText
                anchors.centerIn: parent
                text: "[" + (root.search.scope === Ptyshark.FindScope.PacketDetails ? qsTr("Details") : (root.search.scope === Ptyshark.FindScope.PacketList ? qsTr("List") : qsTr("Bytes"))) + "]"
                textFormat: Text.PlainText
                color: Theme.accentCyan
                bold: true
            }
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    root.search.nextScope();
                    findInput.focus = true;
                }
            }
        }

        // Case-sensitivity pill (String mode only)
        Item {
            visible: root.search.mode === Ptyshark.FindMode.String
            implicitWidth: caseText.implicitWidth + 2
            implicitHeight: 1
            Layout.minimumWidth: visible ? implicitWidth : 0
            Layout.preferredHeight: 1

            Text {
                id: caseText
                anchors.centerIn: parent
                text: root.search.caseSensitive ? qsTr("[Aa]") : qsTr("[aa]")
                textFormat: Text.PlainText
                color: root.search.caseSensitive ? Theme.accentGreen : Theme.textDim
                bold: root.search.caseSensitive
            }
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    root.search.toggleCaseSensitive();
                    findInput.focus = true;
                }
            }
        }

        TextInput {
            id: findInput
            objectName: "findInput"
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            Layout.minimumWidth: 10
            Layout.preferredHeight: 1
            color: Theme.title
            cursorVisible: true
            placeholderText: root.search.mode === Ptyshark.FindMode.DisplayFilter ? qsTr("Display filter expression (e.g. tcp.flags.syn == 1)") : (root.search.mode === Ptyshark.FindMode.HexBytes ? qsTr("Hex bytes (e.g. 47 45 54 or 47:45:54)") : qsTr("Search text…"))

            Keys.onPressed: event => {
                const alt = (event.modifiers & Qt.AltModifier) !== 0;
                const shift = (event.modifiers & Qt.ShiftModifier) !== 0;
                if (event.key === Qt.Key_Escape) {
                    root.closeFind();
                    event.accepted = true;
                } else if (event.key === Qt.Key_M && alt) {
                    root.search.nextMode();
                    event.accepted = true;
                } else if (event.key === Qt.Key_S && alt && root.search.mode === Ptyshark.FindMode.String) {
                    root.search.nextScope();
                    event.accepted = true;
                } else if (event.key === Qt.Key_C && alt && root.search.mode === Ptyshark.FindMode.String) {
                    root.search.toggleCaseSensitive();
                    event.accepted = true;
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    root.triggerFind(!shift);
                    event.accepted = true;
                } else if (event.key === Qt.Key_Tab) {
                    root.search.nextMode();
                    event.accepted = true;
                }
            }
        }

        Text {
            text: qsTr("[↑]")
            textFormat: Text.PlainText
            color: Theme.accentAmber
            bold: true
            MouseArea {
                anchors.fill: parent
                onClicked: root.triggerFind(false)
            }
        }

        Text {
            text: qsTr("[↓]")
            textFormat: Text.PlainText
            color: Theme.accentAmber
            bold: true
            MouseArea {
                anchors.fill: parent
                onClicked: root.triggerFind(true)
            }
        }

        Text {
            text: qsTr("[✕]")
            textFormat: Text.PlainText
            color: Theme.textDim
            MouseArea {
                anchors.fill: parent
                onClicked: root.closeFind()
            }
        }
    }
}
