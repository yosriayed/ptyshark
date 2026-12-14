// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Item {
    id: root

    enum Mode {
        Progress,
        Filter,
        Find,
        GoTo,
        Resize,
        Normal
    }

    required property LiveCaptureController liveCapture
    property string selectedStream: ""
    property bool hasFilter: false
    property bool isProgressActive: false
    property bool isProgressCancellable: false
    property bool isFilterActive: false
    property bool isFindActive: false
    property bool isGoToActive: false
    property bool isResizeModeActive: false
    property bool isZoomed: false
    property bool following: true
    property bool modalActive: false

    readonly property int mode: {
        if (root.isProgressActive) {
            return BottomBar.Mode.Progress;
        }
        if (root.isFilterActive) {
            return BottomBar.Mode.Filter;
        }
        if (root.isFindActive) {
            return BottomBar.Mode.Find;
        }
        if (root.isGoToActive) {
            return BottomBar.Mode.GoTo;
        }
        if (root.isResizeModeActive) {
            return BottomBar.Mode.Resize;
        }
        return BottomBar.Mode.Normal;
    }

    readonly property var actions: {
        switch (root.mode) {
        case BottomBar.Mode.Progress:
            return root.isProgressCancellable ? [
                {
                    key: qsTr("Esc"),
                    label: qsTr("Cancel Operation"),
                    action: "cancelOperation"
                }
            ] : [
                {
                    key: qsTr("Working…"),
                    label: "",
                    action: ""
                }
            ];
        case BottomBar.Mode.Filter:
            return [
                {
                    key: qsTr("Enter"),
                    label: qsTr("Apply Filter"),
                    action: "filterApply"
                },
                {
                    key: qsTr("Tab"),
                    label: qsTr("Complete"),
                    action: "filterComplete"
                },
                {
                    key: "↑↓",
                    label: qsTr("Select"),
                    action: ""
                },
                {
                    key: qsTr("Ctrl+P/N"),
                    label: qsTr("History"),
                    action: ""
                },
                {
                    key: qsTr("Esc"),
                    label: qsTr("Cancel"),
                    action: "filterCancel"
                }
            ];
        case BottomBar.Mode.Find:
            return [
                {
                    key: qsTr("Enter"),
                    label: qsTr("Find Next"),
                    action: "findNext"
                },
                {
                    key: qsTr("⇧Enter"),
                    label: qsTr("Prev"),
                    action: "findPrev"
                },
                {
                    key: qsTr("Alt+M"),
                    label: qsTr("Mode"),
                    action: "findMode"
                },
                {
                    key: qsTr("Esc"),
                    label: qsTr("Close"),
                    action: "findClose"
                }
            ];
        case BottomBar.Mode.GoTo:
            return [
                {
                    key: qsTr("Enter"),
                    label: qsTr("Jump"),
                    action: "gotoSubmit"
                },
                {
                    key: qsTr("Esc"),
                    label: qsTr("Cancel"),
                    action: "gotoCancel"
                }
            ];
        case BottomBar.Mode.Resize:
            return [
                {
                    key: "↑↓←→/HJKL",
                    label: qsTr("Resize Pane"),
                    action: ""
                },
                {
                    key: "Alt+=",
                    label: qsTr("Balance"),
                    action: "balance"
                },
                {
                    key: qsTr("Enter/Esc"),
                    label: qsTr("Done"),
                    action: "resizeDone"
                }
            ];
        default:
            {
                const list = [
                    {
                        key: "Y",
                        label: qsTr("Copy"),
                        action: "copy"
                    },
                    {
                        key: "/",
                        label: qsTr("Filter"),
                        action: "filter"
                    }
                ];
                if (root.selectedStream.length > 0) {
                    list.push({
                        key: "→",
                        label: root.selectedStream,
                        action: "followStream"
                    });
                    list.push({
                        key: qsTr("Shift+→"),
                        label: qsTr("Follow"),
                        action: "followDialog"
                    });
                }
                if (root.liveCapture.capturing) {
                    list.push({
                        key: "F",
                        label: root.following ? qsTr("Following") : qsTr("Scrolled"),
                        action: "followToggle"
                    });
                }
                list.push({
                    key: "S",
                    label: root.liveCapture.capturing ? qsTr("Stop") : qsTr("Capture"),
                    action: "captureToggle"
                });
                list.push({
                    key: "I",
                    label: qsTr("Iface"),
                    action: "openPicker"
                });
                if (root.width >= LayoutMetrics.bottomBarClearWidth || root.selectedStream.length === 0 || root.hasFilter) {
                    list.push({
                        key: "C",
                        label: qsTr("Clear"),
                        action: "clearFilter"
                    });
                }
                if (root.width >= LayoutMetrics.bottomBarZoomWidth || root.isZoomed) {
                    list.push({
                        key: "Z",
                        label: root.isZoomed ? qsTr("Unzoom") : qsTr("Zoom"),
                        action: "zoom"
                    });
                }
                if (root.width >= LayoutMetrics.bottomBarSettingsWidth) {
                    list.push({
                        key: "O",
                        label: qsTr("Settings"),
                        action: "settings"
                    });
                }
                if (root.width >= LayoutMetrics.bottomBarHelpWidth) {
                    list.push({
                        key: "?",
                        label: qsTr("Help"),
                        action: "help"
                    });
                }
                if (root.width >= LayoutMetrics.bottomBarQuitWidth) {
                    list.push({
                        key: "Q",
                        label: qsTr("Quit"),
                        action: "quit"
                    });
                }
                return list;
            }
        }
    }

    signal actionTriggered(string actionId)

    function triggerAction(actionId: string): void {
        if (actionId.length > 0) {
            root.actionTriggered(actionId);
        }
    }

    height: 1

    component ShortcutBadge: Item {
        id: badge
        property string keyText: ""
        property string labelText: ""
        property bool clickable: false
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
            enabled: badge.clickable
            onClicked: badge.clicked()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
    }

    Row {
        visible: !root.modalActive
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: 1
            rightMargin: 1
            verticalCenter: parent.verticalCenter
        }
        clip: true

        Repeater {
            model: root.actions
            delegate: ShortcutBadge {
                id: badgeDelegate
                required property var modelData

                keyText: badgeDelegate.modelData.key
                labelText: badgeDelegate.modelData.label
                clickable: badgeDelegate.modelData.action.length > 0
                onClicked: Qt.callLater(root.triggerAction, badgeDelegate.modelData.action)
            }
        }
    }
}
