// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    required property CaptureController controller
    property int selectedIndex: 0
    property string captureFilterText: ""

    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 4 : 88, 88)
    height: Math.min(parent ? parent.height - 4 : 20, 20)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnOutsideClick
    initialFocusItem: cfilterInput
    focusPolicy: Qt.StrongFocus

    Connections {
        target: root.controller
        function onInterfaceListChanged() {
            if (root.controller.interfaceList.length > 0) {
                if (root.selectedIndex < 0 || root.selectedIndex >= root.controller.interfaceList.length) {
                    root.selectedIndex = 0
                }
            }
        }
    }

    function openPicker() {
        if (root.controller.interfaceList.length > 0) {
            root.selectedIndex = Math.min(Math.max(0, root.selectedIndex), root.controller.interfaceList.length - 1)
        } else {
            root.selectedIndex = 0
        }
        root.open()
    }

    function selectPrevious() {
        if (root.selectedIndex > 0) root.selectedIndex--
    }

    function selectNext() {
        if (root.selectedIndex < root.controller.interfaceList.length - 1) root.selectedIndex++
    }

    function selectCurrent() {
        if (root.controller.interfaceList.length > 0 && root.selectedIndex >= 0 && root.selectedIndex < root.controller.interfaceList.length) {
            const iface = root.controller.interfaceList[root.selectedIndex]
            const filterText = (cfilterInput.text || "").trim()
            root.captureFilterText = filterText
            root.controller.startCapture(iface.name, filterText)
            root.close()
        }
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Up) {
            root.selectPrevious()
            event.accepted = true
        } else if (event.key === Qt.Key_Down) {
            root.selectNext()
            event.accepted = true
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.selectCurrent()
            event.accepted = true
        }
    }

    Box {
        id: pickerBox
        anchors.fill: parent
        active: true
        color: Theme.bg
        heading: "Select Capture Interface"
        headingColor: Theme.accentCyan
        badge: "[" + root.controller.interfaceList.length + " available]"
        badgeColor: Theme.accentGreen
        trailingTitle: "[Enter] Start  [Esc] Cancel"
        trailingTitleColor: Theme.accentAmber
        footerLeft: {
            if (root.controller.interfaceStatsRevision < 0) return ""
            if (root.controller.interfaceList.length > 0 && root.selectedIndex >= 0 && root.selectedIndex < root.controller.interfaceList.length) {
                const iface = root.controller.interfaceList[root.selectedIndex]
                const name = (iface && iface.name) ? iface.name : ""
                const rate = root.controller.interfaceRate(name)
                if (rate > 0) return "Traffic on " + name + ": " + rate + " pkts/s"
                if (root.controller.interfaceIsActive(name)) return "Active interface (" + name + ")"
            }
            return ""
        }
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
                text: "#"
                textFormat: Text.PlainText
                color: Theme.textDim
                bold: true
            }
            Text {
                Layout.preferredWidth: 12
                Layout.minimumWidth: 12
                Layout.preferredHeight: 1
                text: "Interface"
                textFormat: Text.PlainText
                color: Theme.textDim
                bold: true
            }
            Text {
                Layout.preferredWidth: 14
                Layout.minimumWidth: 14
                Layout.preferredHeight: 1
                text: "Activity"
                textFormat: Text.PlainText
                color: Theme.textDim
                bold: true
            }
            Text {
                Layout.preferredWidth: 10
                Layout.minimumWidth: 10
                Layout.preferredHeight: 1
                text: "Type"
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
                text: "Description"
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
            model: root.controller.interfaceList
            currentIndex: root.selectedIndex
            onCurrentIndexChanged: {
                if (root.selectedIndex !== currentIndex) root.selectedIndex = currentIndex
            }

            delegate: Item {
                id: itemDelegate
                required property int index
                required property var modelData

                width: Math.max(1, ifaceListView.width - ifaceListView.rightPadding)
                height: 1

                readonly property bool isSelected: itemDelegate.index === root.selectedIndex
                readonly property bool hasTraffic: root.controller.interfaceStatsRevision >= 0 &&
                                                   root.controller.interfaceIsActive(itemDelegate.modelData.name || "")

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
                        text: itemDelegate.modelData.name || ""
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : Theme.accentCyan
                        bold: true
                    }

                    ActivitySparkline {
                        Layout.preferredWidth: 14
                        Layout.minimumWidth: 14
                        Layout.preferredHeight: 1
                        controller: root.controller
                        interfaceName: itemDelegate.modelData.name || ""
                        revision: root.controller.interfaceStatsRevision
                        isSelected: itemDelegate.isSelected
                    }

                    Text {
                        Layout.preferredWidth: 10
                        Layout.minimumWidth: 10
                        Layout.preferredHeight: 1
                        text: itemDelegate.modelData.loopback ? "[Loopback]" : "[Physical]"
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : (itemDelegate.modelData.loopback ? Theme.accentAmber : (itemDelegate.hasTraffic ? Theme.accentGreen : Theme.textDim))
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        Layout.minimumWidth: 10
                        Layout.preferredHeight: 1
                        clip: true
                        text: itemDelegate.modelData.description || "(No description)"
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : Theme.textPrimary
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        root.selectedIndex = itemDelegate.index
                        root.selectCurrent()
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
                text: "Capture filter:"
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
                placeholderText: "e.g. tcp port 80 or icmp (Enter to start)"
                onAccepted: {
                    root.captureFilterText = text
                    root.selectCurrent()
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Up) {
                        root.selectPrevious()
                        event.accepted = true
                    } else if (event.key === Qt.Key_Down) {
                        root.selectNext()
                        event.accepted = true
                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        root.captureFilterText = text
                        root.selectCurrent()
                        event.accepted = true
                    }
                }
            }
        }
    }
}
