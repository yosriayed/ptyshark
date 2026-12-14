// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    required property InterfaceListModel interfaces
    required property LiveCaptureController liveCapture
    property int selectedIndex: 0

    function openPicker(): void {
        if (root.interfaces.count > 0) {
            root.selectedIndex = Math.min(Math.max(0, root.selectedIndex), root.interfaces.count - 1);
        } else {
            root.selectedIndex = 0;
        }
        root.interfaces.highlightedRow = root.selectedIndex;
        root.open();
    }

    function selectPrevious(): void {
        if (root.selectedIndex > 0) {
            root.selectedIndex--;
        }
    }

    function selectNext(): void {
        if (root.selectedIndex < root.interfaces.count - 1) {
            root.selectedIndex++;
        }
    }

    function selectCurrent(): void {
        if (root.interfaces.count > 0 && root.selectedIndex >= 0 && root.selectedIndex < root.interfaces.count) {
            const ifaceName = root.interfaces.interfaceNameAt(root.selectedIndex);
            const filterText = (cfilterInput.text || "").trim();
            if (root.liveCapture.startCapture(ifaceName, filterText)) {
                root.close();
            }
        }
    }

    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 4 : 88, 88)
    height: Math.min(parent ? parent.height - 4 : 20, 20)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnOutsideClick
    initialFocusItem: cfilterInput
    focusPolicy: Qt.StrongFocus

    onSelectedIndexChanged: {
        root.interfaces.highlightedRow = root.selectedIndex;
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Up) {
            root.selectPrevious();
            event.accepted = true;
        } else if (event.key === Qt.Key_Down) {
            root.selectNext();
            event.accepted = true;
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.selectCurrent();
            event.accepted = true;
        }
    }

    Connections {
        target: root.interfaces
        function onCountChanged(): void {
            if (root.interfaces.count > 0) {
                if (root.selectedIndex < 0 || root.selectedIndex >= root.interfaces.count) {
                    root.selectedIndex = 0;
                }
            } else {
                root.selectedIndex = 0;
            }
        }
    }

    Box {
        id: pickerBox
        anchors.fill: parent
        active: true
        color: Theme.bg
        heading: qsTr("Select Capture Interface")
        headingColor: Theme.accentCyan
        badge: qsTr("[%1 available]").arg(root.interfaces.count)
        badgeColor: Theme.accentGreen
        trailingTitle: qsTr("[Enter] Start  [Esc] Cancel")
        trailingTitleColor: Theme.accentAmber
        footerLeft: root.interfaces.highlightedSummary
        footerLeftColor: Theme.accentGreen

        // Column headers
        RowLayout {
            id: headerRow
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
            }
            height: 1
            leftPadding: 1
            rightPadding: 2
            spacing: 2

            Text {
                Layout.preferredWidth: 3
                Layout.minimumWidth: 3
                Layout.preferredHeight: 1
                text: qsTr("#")
                textFormat: Text.PlainText
                color: Theme.textDim
                bold: true
            }
            Text {
                Layout.preferredWidth: 12
                Layout.minimumWidth: 12
                Layout.preferredHeight: 1
                text: qsTr("Interface")
                textFormat: Text.PlainText
                color: Theme.textDim
                bold: true
            }
            Text {
                Layout.preferredWidth: 14
                Layout.minimumWidth: 14
                Layout.preferredHeight: 1
                text: qsTr("Activity")
                textFormat: Text.PlainText
                color: Theme.textDim
                bold: true
            }
            Text {
                Layout.preferredWidth: 10
                Layout.minimumWidth: 10
                Layout.preferredHeight: 1
                text: qsTr("Type")
                textFormat: Text.PlainText
                color: Theme.textDim
                bold: true
            }
            Text {
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.minimumWidth: 10
                Layout.preferredHeight: 1
                clip: true
                text: qsTr("Description")
                textFormat: Text.PlainText
                color: Theme.textDim
                bold: true
            }
        }

        // Interface list
        ListView {
            id: ifaceListView
            anchors {
                left: parent.left
                right: parent.right
                top: headerRow.bottom
                bottom: cfilterRow.top
                bottomMargin: 1
            }
            rightPadding: 1
            clip: true
            model: root.interfaces
            currentIndex: root.selectedIndex
            onCurrentIndexChanged: {
                if (root.selectedIndex !== currentIndex) {
                    root.selectedIndex = currentIndex;
                }
            }

            delegate: Item {
                id: itemDelegate
                required property int index
                required property string name
                required property string description
                required property bool loopback
                required property bool active
                required property var points

                readonly property bool isSelected: itemDelegate.index === root.selectedIndex

                width: Math.max(1, ifaceListView.width - ifaceListView.rightPadding)
                height: 1

                Rectangle {
                    anchors.fill: parent
                    color: itemDelegate.isSelected ? Theme.selectedBg : "transparent"
                }

                RowLayout {
                    anchors.fill: parent
                    leftPadding: 1
                    rightPadding: 1
                    spacing: 2

                    Text {
                        Layout.preferredWidth: 3
                        Layout.minimumWidth: 3
                        Layout.preferredHeight: 1
                        text: (itemDelegate.index + 1) + "."
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : Theme.textDim
                        bold: itemDelegate.isSelected
                    }

                    Text {
                        Layout.preferredWidth: 12
                        Layout.minimumWidth: 12
                        Layout.preferredHeight: 1
                        clip: true
                        text: itemDelegate.name
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : Theme.accentCyan
                        bold: true
                    }

                    ActivitySparkline {
                        Layout.preferredWidth: 14
                        Layout.minimumWidth: 14
                        Layout.preferredHeight: 1
                        points: itemDelegate.points
                        selected: itemDelegate.isSelected
                        selectedColor: Theme.selectedFg
                    }

                    Text {
                        Layout.preferredWidth: 10
                        Layout.minimumWidth: 10
                        Layout.preferredHeight: 1
                        text: itemDelegate.loopback ? qsTr("[Loopback]") : qsTr("[Physical]")
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : (itemDelegate.loopback ? Theme.accentAmber : (itemDelegate.active ? Theme.accentGreen : Theme.textDim))
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        Layout.minimumWidth: 10
                        Layout.preferredHeight: 1
                        clip: true
                        text: itemDelegate.description.length > 0 ? itemDelegate.description : qsTr("(No description)")
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : Theme.textPrimary
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        root.selectedIndex = itemDelegate.index;
                        Qt.callLater(root.selectCurrent);
                    }
                }
            }
        }

        // Filter input area
        RowLayout {
            id: cfilterRow
            anchors {
                left: parent.left
                right: parent.right
                bottom: parent.bottom
                leftMargin: 1
                rightMargin: 1
                bottomMargin: 1
            }
            height: 1
            spacing: 1

            Text {
                Layout.minimumWidth: implicitWidth
                text: qsTr("Capture filter:")
                textFormat: Text.PlainText
                color: Theme.accentAmber
                bold: true
            }

            TextInput {
                id: cfilterInput
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.minimumWidth: 10
                Layout.preferredHeight: 1
                color: Theme.title
                placeholderText: qsTr("e.g. tcp port 80 or icmp (Enter to start)")
                onAccepted: {
                    root.selectCurrent();
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Up) {
                        root.selectPrevious();
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Down) {
                        root.selectNext();
                        event.accepted = true;
                    }
                }
            }
        }
    }
}
