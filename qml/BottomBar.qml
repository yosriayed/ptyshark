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

    signal filterClicked()
    signal followStreamClicked()
    signal followStreamDialogClicked()
    signal followToggled()
    signal filterApplyClicked()
    signal filterCancelClicked()
    signal pickerStartClicked()
    signal pickerCancelClicked()
    signal settingsClicked()
    signal settingsCloseClicked()
    signal copyClicked()
    signal zoomClicked()
    signal resizeDoneClicked()
    signal balanceClicked()
    signal followStreamCopyClicked()
    signal followStreamCopyLineClicked()
    signal followStreamToggleMouseClicked()
    signal followStreamCloseClicked()
    signal followStreamNextClicked()
    signal followStreamCaptureClicked()

    height: 1

    component ShortcutBadge: Item {
        id: badge
        property string keyText: ""
        property string labelText: ""
        signal clicked()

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
                color: badge.labelText === "[off]" ? Theme.textDim : Theme.title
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
            labelText: "Select"
        }
        ShortcutBadge {
            keyText: "Enter"
            labelText: "Start Capture"
            onClicked: root.pickerStartClicked()
        }
        ShortcutBadge {
            keyText: "Esc"
            labelText: "Cancel"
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
            keyText: "Enter"
            labelText: "Apply Filter"
            onClicked: root.filterApplyClicked()
        }
        ShortcutBadge {
            keyText: "Tab"
            labelText: "Complete"
        }
        ShortcutBadge {
            keyText: "↑↓"
            labelText: "Select"
        }
        ShortcutBadge {
            keyText: "Esc"
            labelText: "Cancel"
            onClicked: root.filterCancelClicked()
        }
        ShortcutBadge {
            keyText: "Ctrl+A"
            labelText: "Select All"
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
            labelText: "Section"
        }
        ShortcutBadge {
            keyText: "← →"
            labelText: "Change"
        }
        ShortcutBadge {
            keyText: "Enter/Esc"
            labelText: "Close"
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
            labelText: root.followStreamHasMultiSelection ? ("Copy Sel (" + root.followStreamMultiCount + "L)") : "Copy Stream"
            onClicked: root.followStreamCopyClicked()
        }
        ShortcutBadge {
            keyText: "⇧Y"
            labelText: "Copy Line"
            onClicked: root.followStreamCopyLineClicked()
        }
        ShortcutBadge {
            keyText: "M"
            labelText: root.followStreamNativeMouse ? "Mouse: Native" : "Mouse: App"
            onClicked: root.followStreamToggleMouseClicked()
        }
        ShortcutBadge {
            keyText: "D/Tab"
            labelText: "Direction"
        }
        ShortcutBadge {
            keyText: "H"
            labelText: "Format"
        }
        ShortcutBadge {
            keyText: "← →"
            labelText: "Stream"
            onClicked: root.followStreamNextClicked()
        }
        ShortcutBadge {
            visible: root.controller.capturing || (root.controller.captureStopped && root.controller.captureInterface.length > 0)
            keyText: "S"
            labelText: root.controller.capturing ? "Stop" : "Capture"
            onClicked: root.followStreamCaptureClicked()
        }
        ShortcutBadge {
            keyText: "Enter"
            labelText: "Apply Filter"
        }
        ShortcutBadge {
            keyText: "Esc"
            labelText: root.followStreamHasMultiSelection ? "Clear Sel" : "Close"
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
            labelText: "Resize Pane"
        }
        ShortcutBadge {
            keyText: "Alt+="
            labelText: "Balance"
            onClicked: root.balanceClicked()
        }
        ShortcutBadge {
            keyText: "Enter/Esc"
            labelText: "Done"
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
            labelText: "Copy"
            onClicked: root.copyClicked()
        }
        ShortcutBadge {
            keyText: "/"
            labelText: "Filter"
            onClicked: root.filterClicked()
        }
        ShortcutBadge {
            visible: root.controller.selectedStream.length > 0
            keyText: "→"
            labelText: root.controller.selectedStream.length > 0 ? root.controller.selectedStream : "Stream"
            onClicked: root.followStreamClicked()
        }
        ShortcutBadge {
            visible: root.controller.selectedStream.length > 0
            keyText: "Shift+→"
            labelText: "Follow"
            onClicked: root.followStreamDialogClicked()
        }
        ShortcutBadge {
            visible: root.controller.capturing
            keyText: "F"
            labelText: root.following ? "Following" : "Scrolled"
            onClicked: root.followToggled()
        }
        ShortcutBadge {
            keyText: "S"
            labelText: root.controller.capturing ? "Stop" : "Capture"
            onClicked: root.controller.toggleCapture()
        }
        ShortcutBadge {
            keyText: "I"
            labelText: "Iface"
            onClicked: root.controller.setInterfacePickerOpen(true)
        }
        ShortcutBadge {
            visible: root.width >= 85 || root.controller.selectedStream.length === 0 || root.controller.filter.length > 0
            keyText: "C"
            labelText: "Clear"
            onClicked: root.controller.clearFilter()
        }
        ShortcutBadge {
            visible: root.width >= 108 || root.isZoomed
            keyText: "Z"
            labelText: root.isZoomed ? "Unzoom" : "Zoom"
            onClicked: root.zoomClicked()
        }
        ShortcutBadge {
            visible: root.width >= 95
            keyText: "O"
            labelText: "Settings"
            onClicked: root.settingsClicked()
        }
        ShortcutBadge {
            visible: root.width >= 85
            keyText: "Q"
            labelText: "Quit"
            onClicked: Qt.quit()
        }
    }
}
