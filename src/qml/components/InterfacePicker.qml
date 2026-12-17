// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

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
        } else if (event.key !== Qt.Key_Escape) {
            // Modal key trap: consume unhandled keys so background shortcuts never leak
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

    Rectangle {
        id: dialogFrame
        anchors.fill: parent
        color: Theme.bg
        border.style: Border.Single
        border.color: Theme.borderFocus

        Item {
            id: innerArea
            anchors.fill: parent

            // Interior title bar
            Item {
                id: titleBar
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                }
                height: 1

                Rectangle {
                    anchors.fill: parent
                    color: Theme.chromeBg
                }

                RowLayout {
                    anchors {
                        fill: parent
                        leftMargin: 2
                        rightMargin: 2
                    }
                    spacing: 2

                    Text {
                        text: qsTr("Select Capture Interface")
                        textFormat: Text.PlainText
                        color: Theme.title
                        bold: true
                    }

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("%1 available").arg(root.interfaces.count)
                        textFormat: Text.PlainText
                        color: root.interfaces.count > 0 ? Theme.accentGreen : Theme.textDim
                        clip: true
                    }

                    ActionPill {
                        id: closeButton
                        Layout.preferredWidth: implicitWidth
                        Layout.minimumWidth: implicitWidth
                        Layout.preferredHeight: 1
                        keyText: qsTr("[Esc]")
                        labelText: qsTr("Close")
                        onActivated: root.close()
                    }
                }
            }

            // Column headers
            RowLayout {
                id: headerRow
                anchors {
                    left: parent.left
                    right: parent.right
                    top: titleBar.bottom
                    topMargin: 1
                }
                height: 1
                leftPadding: 2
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

            // Interior footer bar
            Item {
                id: footerBar
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }
                height: 1

                Rectangle {
                    anchors.fill: parent
                    color: Theme.chromeBg
                }

                RowLayout {
                    anchors {
                        fill: parent
                        leftMargin: 2
                        rightMargin: 2
                    }
                    spacing: 2

                    ActionPill {
                        id: startButton
                        Layout.preferredWidth: implicitWidth
                        Layout.minimumWidth: implicitWidth
                        Layout.preferredHeight: 1
                        keyText: qsTr("[Enter]")
                        labelText: qsTr("Start Capture")
                        deferActivation: true
                        onActivated: root.selectCurrent()
                    }

                    Text {
                        visible: root.interfaces.highlightedSummary.length > 0
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        text: root.interfaces.highlightedSummary
                        textFormat: Text.PlainText
                        color: Theme.accentGreen
                        clip: true
                    }

                    Item {
                        visible: root.interfaces.highlightedSummary.length === 0
                        Layout.fillWidth: true
                    }

                    Text {
                        text: qsTr("↑↓ Select  Type BPF")
                        textFormat: Text.PlainText
                        color: Theme.textDim
                        clip: true
                    }
                }
            }

            // Capture filter input row
            Item {
                id: cfilterRow
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: footerBar.top
                }
                height: 1

                Rectangle {
                    anchors.fill: parent
                    color: Theme.barBg
                }

                Text {
                    anchors {
                        left: parent.left
                        top: parent.top
                    }
                    visible: cfilterInput.activeFocus
                    text: "▌"
                    textFormat: Text.PlainText
                    color: Theme.borderFocus
                }

                RowLayout {
                    anchors {
                        fill: parent
                        leftMargin: 2
                        rightMargin: 2
                    }
                    spacing: 1

                    Text {
                        Layout.minimumWidth: implicitWidth
                        text: qsTr("Capture filter:")
                        textFormat: Text.PlainText
                        color: Theme.title
                        bold: true
                    }

                    TextInput {
                        id: cfilterInput
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        Layout.minimumWidth: 10
                        Layout.preferredHeight: 1
                        color: Theme.title
                        cursorVisible: true
                        placeholderText: qsTr("BPF expression, e.g. tcp port 80 or icmp")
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

            // Single hairline divider above capture filter
            Text {
                id: filterDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: cfilterRow.top
                }
                height: 1
                text: "─".repeat(Math.max(1, width))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            // Interface list
            ListView {
                id: ifaceListView
                anchors {
                    left: parent.left
                    right: parent.right
                    top: headerRow.bottom
                    bottom: filterDivider.top
                }
                rightPadding: 1
                clip: true
                reuseItems: true
                model: root.visible ? root.interfaces : null
                currentIndex: root.visible ? root.selectedIndex : -1
                onCurrentIndexChanged: {
                    if (root.visible && currentIndex >= 0 && root.selectedIndex !== currentIndex) {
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
                        leftPadding: 0
                        rightPadding: 1
                        spacing: 2

                        Text {
                            Layout.preferredWidth: 5
                            Layout.minimumWidth: 5
                            Layout.preferredHeight: 1
                            text: (itemDelegate.isSelected ? "▸ " : "  ") + (itemDelegate.index + 1) + "."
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
                            lowColor: Theme.sparkLow
                            mediumColor: Theme.sparkMedium
                            elevatedColor: Theme.sparkElevated
                            highColor: Theme.sparkHigh
                            criticalColor: Theme.sparkCritical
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

            // Empty / error state inside list body
            Text {
                anchors {
                    left: parent.left
                    right: parent.right
                    top: headerRow.bottom
                    leftMargin: 2
                    rightMargin: 2
                    topMargin: 1
                }
                visible: root.interfaces.count === 0
                text: root.interfaces.lastError.length > 0 ? root.interfaces.lastError : qsTr("No capture interfaces found.")
                textFormat: Text.PlainText
                color: root.interfaces.lastError.length > 0 ? Theme.accentAmber : Theme.textDim
                clip: true
            }
        }
    }
}
