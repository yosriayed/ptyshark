// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

TableView {
    id: packets
    objectName: "packets"

    required property CaptureSession session
    required property LiveCaptureController liveCapture
    property bool following: true

    signal packetSelectionChanged
    signal followStreamRequested
    signal followStreamDialogRequested

    function jumpToNewest(): void {
        if (packets.session.visibleCount > 0) {
            packets.session.selectRow(packets.session.visibleCount - 1);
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

    model: packets.session.packets
    showOuterBorder: false
    showColumnGrid: false
    showRowGrid: false
    gridStyle: TableView.Single
    gridColor: Theme.divLine
    headerColor: Theme.title
    textColor: Theme.textPrimary
    selectionColor: packets.activeFocus ? Theme.selectedBg : Theme.inactiveSelectedBg
    selectedTextColor: packets.activeFocus ? Theme.selectedFg : Theme.inactiveSelectedFg
    stretchLastColumn: true
    selectedRow: packets.session.selectedRow
    columns: packets.session.columnsForLayout(packets.width, packets.session.sortColumn, packets.session.sortOrder)

    onHeaderClicked: column => packets.session.sortByColumn(column)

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
        if (packets.session.filter.length > 0) {
            packets.session.clearFilter();
            event.accepted = true;
        }
    }

    onSelectedRowChanged: {
        if (packets.selectedRow < 0) {
            return;
        }
        if (packets.selectedRow !== packets.session.selectedRow && !packets.session.busy) {
            packets.packetSelectionChanged();
            packets.session.selectRow(packets.selectedRow);
            if (packets.liveCapture.capturing && packets.session.visibleCount > 0) {
                packets.following = (packets.selectedRow === packets.session.visibleCount - 1);
            }
        }
    }

    Timer {
        id: followThrottleTimer
        interval: 50
        repeat: false
        onTriggered: {
            if (packets.liveCapture.capturing && packets.following && packets.session.visibleCount > 0) {
                packets.session.selectRow(packets.session.visibleCount - 1);
            }
        }
    }

    Connections {
        target: packets.session
        function onBusyChanged(): void {
            if (!packets.session.busy && packets.selectedRow >= 0 && packets.selectedRow !== packets.session.selectedRow && packets.selectedRow < packets.session.visibleCount) {
                packets.session.selectRow(packets.selectedRow);
            }
        }
        function onVisibleCountChanged(): void {
            if (packets.liveCapture.capturing && packets.following && packets.session.visibleCount > 0) {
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
                if (packets.session.visibleCount > 0) {
                    packets.session.selectRow(packets.session.visibleCount - 1);
                }
            } else {
                followThrottleTimer.stop();
                if (packets.following && packets.session.visibleCount > 0) {
                    packets.session.selectRow(packets.session.visibleCount - 1);
                }
            }
        }
    }

    Column {
        id: emptyPidHint
        objectName: "emptyPidHint"
        visible: packets.session.runSession.active && packets.session.runSession.processFilterActive && packets.session.totalCount > 0 && packets.session.visibleCount === 0 && packets.height >= 3
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: 1
            rightMargin: 1
        }
        y: 2
        spacing: 0

        Text {
            width: parent.width
            clip: true
            text: qsTr("No packets matched PID filter (%1 captured) — press [P] for all traffic").arg(packets.session.totalCount)
            textFormat: Text.PlainText
            color: Theme.accentCyan
        }

        Text {
            visible: packets.height >= 4
            width: parent.width
            clip: true
            text: qsTr("Short-lived plain TCP/UDP sockets can exit before dumpcap scans /proc")
            textFormat: Text.PlainText
            color: Theme.textDim
        }
    }
}
