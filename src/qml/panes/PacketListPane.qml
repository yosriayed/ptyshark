// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

TableView {
    id: packets
    objectName: "packets"

    required property CaptureController controller
    required property LiveCaptureController liveCapture
    property bool following: true

    signal packetSelectionChanged
    signal followStreamRequested
    signal followStreamDialogRequested

    function jumpToNewest(): void {
        if (packets.controller.visibleCount > 0) {
            packets.controller.selectRow(packets.controller.visibleCount - 1);
            packets.following = true;
        }
    }

    function toggleFollowing(): void {
        if (packets.following) {
            packets.following = false;
        } else {
            jumpToNewest();
        }
    }

    model: packets.controller.packets
    showOuterBorder: false
    showColumnGrid: false
    showRowGrid: false
    gridStyle: TableView.Single
    gridColor: Theme.divLine
    headerColor: Theme.title
    textColor: Theme.textPrimary
    selectionColor: Theme.selectedBg
    selectedTextColor: Theme.selectedFg
    stretchLastColumn: true
    selectedRow: packets.controller.selectedRow
    columns: packets.controller.columnsForLayout(packets.width, packets.controller.sortColumn, packets.controller.sortOrder)

    onHeaderClicked: column => packets.controller.sortByColumn(column)

    Keys.priority: Keys.BeforeItem
    Keys.onUpPressed: event => {
        if ((event.modifiers & Qt.AltModifier) !== 0) {
            return;
        }
        if (packets.selectedRow <= 0) {
            event.accepted = true;
        }
    }
    Keys.onRightPressed: event => {
        if ((event.modifiers & Qt.AltModifier) !== 0) {
            return;
        }
        if ((event.modifiers & Qt.ShiftModifier) !== 0) {
            packets.followStreamDialogRequested();
        } else {
            packets.followStreamRequested();
        }
        event.accepted = true;
    }
    Keys.onLeftPressed: event => {
        if ((event.modifiers & Qt.AltModifier) !== 0) {
            return;
        }
        if (packets.controller.filter.length > 0) {
            packets.controller.clearFilter();
            event.accepted = true;
        }
    }

    onSelectedRowChanged: {
        if (packets.selectedRow < 0) {
            return;
        }
        if (packets.selectedRow !== packets.controller.selectedRow && !packets.controller.busy) {
            packets.packetSelectionChanged();
            packets.controller.selectRow(packets.selectedRow);
            if (packets.liveCapture.capturing && packets.controller.visibleCount > 0) {
                packets.following = (packets.selectedRow === packets.controller.visibleCount - 1);
            }
        }
    }

    Timer {
        id: followThrottleTimer
        interval: 50
        repeat: false
        onTriggered: {
            if (packets.liveCapture.capturing && packets.following && packets.controller.visibleCount > 0) {
                packets.controller.selectRow(packets.controller.visibleCount - 1);
            }
        }
    }

    Connections {
        target: packets.controller
        function onBusyChanged(): void {
            if (!packets.controller.busy && packets.selectedRow >= 0 && packets.selectedRow !== packets.controller.selectedRow && packets.selectedRow < packets.controller.visibleCount) {
                packets.controller.selectRow(packets.selectedRow);
            }
        }
        function onVisibleCountChanged(): void {
            if (packets.liveCapture.capturing && packets.following && packets.controller.visibleCount > 0) {
                if (!followThrottleTimer.running) {
                    followThrottleTimer.restart();
                }
            }
        }
    }

    Connections {
        target: packets.liveCapture
        function onCapturingChanged(): void {
            if (packets.liveCapture.capturing) {
                packets.following = true;
                if (packets.controller.visibleCount > 0) {
                    packets.controller.selectRow(packets.controller.visibleCount - 1);
                }
            } else {
                followThrottleTimer.stop();
                if (packets.following && packets.controller.visibleCount > 0) {
                    packets.controller.selectRow(packets.controller.visibleCount - 1);
                }
            }
        }
    }
}
