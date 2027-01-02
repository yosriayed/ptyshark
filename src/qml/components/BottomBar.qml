// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    enum Mode {
        Progress,
        Filter,
        Find,
        GoTo,
        Resize,
        PtyInput,
        Normal
    }

    required property LiveCaptureController liveCapture
    required property RunSessionController runSession
    property string activePaneId: "packets"
    property int dataSourceCount: 1
    property string selectedStream: ""
    property bool hasFilter: false
    property bool isProgressActive: false
    property bool isProgressCancellable: false
    property bool isFilterActive: false
    property bool isFindActive: false
    property bool isGoToActive: false
    property bool isResizeModeActive: false
    property bool isPtyInputCaptured: false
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
        if (root.isPtyInputCaptured) {
            return BottomBar.Mode.PtyInput;
        }
        return BottomBar.Mode.Normal;
    }

    function fitToWidth(candidates: var, availWidth: int): var {
        const result = [];
        let used = 0;
        const limit = Math.max(0, availWidth);
        for (let i = 0; i < candidates.length; ++i) {
            const item = candidates[i];
            const itemW = item.key.length + (item.label.length > 0 ? (1 + item.label.length) : 0) + 2;
            if (result.length > 0 && used + itemW > limit) {
                continue;
            }
            result.push(item);
            used += itemW;
        }
        return result;
    }

    readonly property var actions: {
        const avail = Math.max(0, root.width - 2);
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
            return root.fitToWidth([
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
            ], avail);
        case BottomBar.Mode.Find:
            return root.fitToWidth([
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
            ], avail);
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
            return root.fitToWidth([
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
            ], avail);
        case BottomBar.Mode.PtyInput:
            return root.fitToWidth([
                {
                    key: qsTr("Shift+Tab"),
                    label: qsTr("Leave Terminal"),
                    action: "unfocusProcess"
                },
                {
                    key: qsTr("Alt+↑ / Arrows"),
                    label: qsTr("Switch Pane"),
                    action: ""
                },
                {
                    key: qsTr("Alt+4"),
                    label: qsTr("Hide Pane"),
                    action: "togglePane4"
                },
                {
                    key: qsTr("Shift+PgUp/Dn"),
                    label: qsTr("Scroll"),
                    action: ""
                }
            ], avail);
        default:
            {
                const list = [];
                if (root.isZoomed) {
                    list.push({
                        key: "Z",
                        label: qsTr("Unzoom"),
                        action: "zoom"
                    });
                }
                if (root.activePaneId === "details") {
                    list.push({
                        key: "A",
                        label: qsTr("Actions"),
                        action: "fieldActions"
                    });
                    list.push({
                        key: "Y",
                        label: qsTr("Copy"),
                        action: "copy"
                    });
                    list.push({
                        key: "/",
                        label: qsTr("Filter"),
                        action: "filter"
                    });
                    list.push({
                        key: "←→",
                        label: qsTr("Fold"),
                        action: ""
                    });
                } else if (root.activePaneId === "bytes") {
                    list.push({
                        key: "Y",
                        label: qsTr("Copy Hex"),
                        action: "copy"
                    });
                    if (root.dataSourceCount > 1) {
                        list.push({
                            key: "[ / ]",
                            label: qsTr("Buffer"),
                            action: "nextBuffer"
                        });
                    }
                    list.push({
                        key: "/",
                        label: qsTr("Filter"),
                        action: "filter"
                    });
                } else {
                    list.push({
                        key: "Y",
                        label: qsTr("Copy"),
                        action: "copy"
                    });
                    list.push({
                        key: "/",
                        label: qsTr("Filter"),
                        action: "filter"
                    });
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
                }
                if (root.runSession.canRerun) {
                    list.push({
                        key: "R",
                        label: qsTr("Re-run"),
                        action: "rerunCommand"
                    });
                }
                if (root.runSession.active && root.runSession.childPid > 0 && root.runSession.processLookupSupported) {
                    list.push({
                        key: "P",
                        label: root.runSession.processFilterActive ? qsTr("PID Only") : qsTr("All"),
                        action: "toggleProcessFilter"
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
                if (root.hasFilter || root.selectedStream.length === 0 || root.width >= LayoutMetrics.bottomBarClearWidth) {
                    list.push({
                        key: "C",
                        label: qsTr("Clear"),
                        action: "clearFilter"
                    });
                }
                list.push({
                    key: qsTr("Ctrl+F"),
                    label: qsTr("Find"),
                    action: "find"
                });
                if (!root.isZoomed) {
                    list.push({
                        key: "Z",
                        label: qsTr("Zoom"),
                        action: "zoom"
                    });
                }
                list.push({
                    key: "O",
                    label: qsTr("Settings"),
                    action: "settings"
                });
                list.push({
                    key: "?",
                    label: qsTr("Help"),
                    action: "help"
                });
                list.push({
                    key: ":",
                    label: qsTr("Go To"),
                    action: "goto"
                });
                list.push({
                    key: "Q",
                    label: qsTr("Quit"),
                    action: "quit"
                });
                return root.fitToWidth(list, avail);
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
                text: " " + badge.keyText
                textFormat: Text.PlainText
                color: Theme.hiFg
                bold: true
            }
            Text {
                text: badge.labelText.length > 0 ? (" " + badge.labelText + " ") : " "
                textFormat: Text.PlainText
                color: Theme.textSecondary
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
            model: root.actions.length
            delegate: ShortcutBadge {
                id: badgeDelegate
                required property int index
                readonly property var entry: badgeDelegate.index < root.actions.length ? root.actions[badgeDelegate.index] : null

                keyText: badgeDelegate.entry ? badgeDelegate.entry.key : ""
                labelText: badgeDelegate.entry ? badgeDelegate.entry.label : ""
                clickable: badgeDelegate.entry ? badgeDelegate.entry.action.length > 0 : false
                onClicked: {
                    if (badgeDelegate.entry && badgeDelegate.entry.action.length > 0) {
                        Qt.callLater(root.triggerAction, badgeDelegate.entry.action);
                    }
                }
            }
        }
    }
}
