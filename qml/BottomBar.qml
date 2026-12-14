// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Item {
    id: root

    required property CaptureController controller
    property bool isFilterActive: false
    property bool isPickerActive: false
    property bool isSettingsActive: false
    property bool isFollowStreamActive: false
    property bool isResizeModeActive: false
    property bool isZoomed: false
    property bool followStreamHasMultiSelection: false
    property int followStreamMultiCount: 0
    property bool followStreamNativeMouse: false
    property bool following: true

    signal filterClicked
    signal followStreamClicked
    signal followStreamDialogClicked
    signal followToggled
    signal filterApplyClicked
    signal filterCancelClicked
    signal pickerStartClicked
    signal pickerCancelClicked
    signal settingsClicked
    signal settingsCloseClicked
    signal copyClicked
    signal zoomClicked
    signal resizeDoneClicked
    signal balanceClicked
    signal followStreamCopyClicked
    signal followStreamCopyLineClicked
    signal followStreamToggleMouseClicked
    signal followStreamCloseClicked
    signal followStreamNextClicked
    signal followStreamCaptureClicked

    height: 1

    component ShortcutBadge: Item {
        id: badge
        property string keyText: ""
        property string labelText: ""
        signal clicked

        implicitWidth: badgeRow.implicitWidth
        implicitHeight: badgeRow.implicitHeight

        Row {
            id: badgeRow
            spacing: 0

            Text {
                text: " "
                textFormat: Text.PlainText
                color: Theme.divLine
            }
            Text {
                text: badge.keyText
                textFormat: Text.PlainText
                color: Theme.hiFg
                bold: true
            }
            Text {
                text: badge.labelText.length > 0 ? (" " + badge.labelText) : ""
                textFormat: Text.PlainText
                color: Theme.title
            }
            Text {
                text: " "
                textFormat: Text.PlainText
                color: Theme.divLine
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: badge.clicked()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    // 1. When Interface Picker modal is open
    Row {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: 1
            rightMargin: 1
            verticalCenter: parent.verticalCenter
        }
        clip: true
        visible: root.isPickerActive

        ShortcutBadge {
            keyText: "↑↓"
            labelText: qsTr("Select")
        }
        ShortcutBadge {
            keyText: qsTr("Enter")
            labelText: qsTr("Start Capture")
            onClicked: root.pickerStartClicked()
        }
        ShortcutBadge {
            keyText: qsTr("Esc")
            labelText: qsTr("Cancel")
            onClicked: root.pickerCancelClicked()
        }
    }

    // 2. When Display Filter input is active
    Row {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: 1
            rightMargin: 1
            verticalCenter: parent.verticalCenter
        }
        clip: true
        visible: !root.isPickerActive && root.isFilterActive

        ShortcutBadge {
            keyText: qsTr("Enter")
            labelText: qsTr("Apply Filter")
            onClicked: root.filterApplyClicked()
        }
        ShortcutBadge {
            keyText: qsTr("Tab")
            labelText: qsTr("Complete")
        }
        ShortcutBadge {
            keyText: "↑↓"
            labelText: qsTr("Select")
        }
        ShortcutBadge {
            keyText: qsTr("Esc")
            labelText: qsTr("Cancel")
            onClicked: root.filterCancelClicked()
        }
        ShortcutBadge {
            keyText: qsTr("Ctrl+A")
            labelText: qsTr("Select All")
        }
    }

    // 3. When Settings modal is open
    Row {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: 1
            rightMargin: 1
            verticalCenter: parent.verticalCenter
        }
        clip: true
        visible: !root.isPickerActive && !root.isFilterActive && root.isSettingsActive

        ShortcutBadge {
            keyText: "↑↓"
            labelText: qsTr("Section")
        }
        ShortcutBadge {
            keyText: "← →"
            labelText: qsTr("Change")
        }
        ShortcutBadge {
            keyText: qsTr("Enter/Esc")
            labelText: qsTr("Close")
            onClicked: root.settingsCloseClicked()
        }
    }

    // 4. When Follow Stream modal is open
    Row {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: 1
            rightMargin: 1
            verticalCenter: parent.verticalCenter
        }
        clip: true
        visible: !root.isPickerActive && !root.isFilterActive && !root.isSettingsActive && root.isFollowStreamActive

        ShortcutBadge {
            keyText: "Y"
            labelText: root.followStreamHasMultiSelection ? qsTr("Copy Sel (%1L)").arg(root.followStreamMultiCount) : qsTr("Copy Stream")
            onClicked: root.followStreamCopyClicked()
        }
        ShortcutBadge {
            keyText: "⇧Y"
            labelText: qsTr("Copy Line")
            onClicked: root.followStreamCopyLineClicked()
        }
        ShortcutBadge {
            keyText: "M"
            labelText: root.followStreamNativeMouse ? qsTr("Mouse: Native") : qsTr("Mouse: App")
            onClicked: root.followStreamToggleMouseClicked()
        }
        ShortcutBadge {
            keyText: qsTr("D/Tab")
            labelText: qsTr("Direction")
        }
        ShortcutBadge {
            keyText: "H"
            labelText: qsTr("Format")
        }
        ShortcutBadge {
            keyText: "← →"
            labelText: qsTr("Stream")
            onClicked: root.followStreamNextClicked()
        }
        ShortcutBadge {
            visible: root.controller.capturing || (root.controller.captureStopped && root.controller.captureInterface.length > 0)
            keyText: "S"
            labelText: root.controller.capturing ? qsTr("Stop") : qsTr("Capture")
            onClicked: root.followStreamCaptureClicked()
        }
        ShortcutBadge {
            keyText: qsTr("Enter")
            labelText: qsTr("Apply Filter")
        }
        ShortcutBadge {
            keyText: qsTr("Esc")
            labelText: root.followStreamHasMultiSelection ? qsTr("Clear Sel") : qsTr("Close")
            onClicked: root.followStreamCloseClicked()
        }
    }

    // 5. When Resize Mode is active
    Row {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: 1
            rightMargin: 1
            verticalCenter: parent.verticalCenter
        }
        clip: true
        visible: !root.isPickerActive && !root.isFilterActive && !root.isSettingsActive && !root.isFollowStreamActive && root.isResizeModeActive

        ShortcutBadge {
            keyText: "↑↓←→/HJKL"
            labelText: qsTr("Resize Pane")
        }
        ShortcutBadge {
            keyText: "Alt+="
            labelText: qsTr("Balance")
            onClicked: root.balanceClicked()
        }
        ShortcutBadge {
            keyText: qsTr("Enter/Esc")
            labelText: qsTr("Done")
            onClicked: root.resizeDoneClicked()
        }
    }

    // 6. Normal / Cockpit view
    Row {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: 1
            rightMargin: 1
            verticalCenter: parent.verticalCenter
        }
        clip: true
        visible: !root.isPickerActive && !root.isFilterActive && !root.isSettingsActive && !root.isFollowStreamActive && !root.isResizeModeActive

        ShortcutBadge {
            keyText: "Y"
            labelText: qsTr("Copy")
            onClicked: root.copyClicked()
        }
        ShortcutBadge {
            keyText: "/"
            labelText: qsTr("Filter")
            onClicked: root.filterClicked()
        }
        ShortcutBadge {
            visible: root.controller.selectedStream.length > 0
            keyText: "→"
            labelText: root.controller.selectedStream.length > 0 ? root.controller.selectedStream : qsTr("Stream")
            onClicked: root.followStreamClicked()
        }
        ShortcutBadge {
            visible: root.controller.selectedStream.length > 0
            keyText: qsTr("Shift+→")
            labelText: qsTr("Follow")
            onClicked: root.followStreamDialogClicked()
        }
        ShortcutBadge {
            visible: root.controller.capturing
            keyText: "F"
            labelText: root.following ? qsTr("Following") : qsTr("Scrolled")
            onClicked: root.followToggled()
        }
        ShortcutBadge {
            keyText: "S"
            labelText: root.controller.capturing ? qsTr("Stop") : qsTr("Capture")
            onClicked: root.controller.toggleCapture()
        }
        ShortcutBadge {
            keyText: "I"
            labelText: qsTr("Iface")
            onClicked: root.controller.interfacePickerOpen = true
        }
        ShortcutBadge {
            visible: root.width >= 85 || root.controller.selectedStream.length === 0 || root.controller.filter.length > 0
            keyText: "C"
            labelText: qsTr("Clear")
            onClicked: root.controller.clearFilter()
        }
        ShortcutBadge {
            visible: root.width >= 108 || root.isZoomed
            keyText: "Z"
            labelText: root.isZoomed ? qsTr("Unzoom") : qsTr("Zoom")
            onClicked: root.zoomClicked()
        }
        ShortcutBadge {
            visible: root.width >= 95
            keyText: "O"
            labelText: qsTr("Settings")
            onClicked: root.settingsClicked()
        }
        ShortcutBadge {
            visible: root.width >= 85
            keyText: "Q"
            labelText: qsTr("Quit")
            onClicked: Qt.quit()
        }
    }
}
