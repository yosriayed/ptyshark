// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    required property FollowStreamModel followModel
    required property LiveCaptureController liveCapture
    required property int totalPacketCount

    readonly property int currentLineIndex: streamListView.currentIndex
    property int selectionAnchor: 0
    property int selectionLead: 0
    readonly property int minSelection: Math.min(selectionAnchor, selectionLead)
    readonly property int maxSelection: Math.max(selectionAnchor, selectionLead)
    readonly property bool hasMultiSelection: selectionAnchor !== selectionLead
    readonly property int selectionCount: maxSelection - minSelection + 1
    property bool isSelecting: false
    property bool nativeMouseMode: false

    signal filterApplied(string filter)
    signal reportMessage(string message)

    function openForCurrentPacket(): void {
        root.selectionAnchor = 0;
        root.selectionLead = 0;
        root.isSelecting = false;
        streamListView.currentIndex = 0;
        streamListView.contentY = 0;
        root.open();
        root.followModel.openForCurrentPacket();
    }

    function closeStream(): void {
        root.close();
    }

    function toggleCapture(): void {
        if (root.liveCapture.capturing) {
            root.liveCapture.stopCapture();
        } else if (root.liveCapture.captureStopped && root.liveCapture.captureInterface.length > 0) {
            root.liveCapture.restartCapture();
        }
    }

    function prevStream(): void {
        root.followModel.prevStream();
    }

    function nextStream(): void {
        root.followModel.nextStream(root.liveCapture.capturing);
    }

    function toggleDirection(): void {
        root.followModel.toggleDirection();
    }

    function toggleFormat(): void {
        root.followModel.toggleFormat();
    }

    function moveCursor(targetIndex: int, extend: bool): void {
        const count = root.followModel.count;
        if (count === 0) {
            return;
        }
        const clamped = Math.max(0, Math.min(count - 1, targetIndex));
        streamListView.currentIndex = clamped;
        root.selectionLead = clamped;
        if (!extend) {
            root.selectionAnchor = clamped;
        }
        if (clamped === 0) {
            streamListView.contentY = 0;
        } else if (clamped === count - 1) {
            streamListView.contentY = Math.max(0, streamListView.contentHeight - streamListView.height);
        }
    }

    function startSelection(index: int): void {
        if (index < 0 || index >= root.followModel.count) {
            return;
        }
        root.selectionAnchor = index;
        root.selectionLead = index;
        streamListView.currentIndex = index;
        root.isSelecting = true;
    }

    function extendSelection(index: int): void {
        if (index < 0 || index >= root.followModel.count) {
            return;
        }
        root.selectionLead = index;
        streamListView.currentIndex = index;
    }

    function selectAllLines(): void {
        const count = root.followModel.count;
        if (count > 0) {
            root.selectionAnchor = 0;
            root.selectionLead = count - 1;
            streamListView.currentIndex = root.selectionLead;
            root.followModel.statusMessage = qsTr("Selected all %1 lines").arg(count);
        }
    }

    function clearMultiSelection(): void {
        root.selectionAnchor = streamListView.currentIndex;
        root.selectionLead = streamListView.currentIndex;
        root.isSelecting = false;
        root.followModel.statusMessage = "";
    }

    function toggleMouseMode(): void {
        root.nativeMouseMode = !root.nativeMouseMode;
        root.followModel.statusMessage = root.nativeMouseMode ? qsTr("Native terminal mouse active (Shift+drag free selection)") : qsTr("App mouse active (line drag selection)");
    }

    function applyFilterAndClose(): void {
        if (root.followModel.loading || !root.followModel.valid) {
            return;
        }
        const flt = root.followModel.filter;
        if (flt.length > 0) {
            root.filterApplied(flt);
        }
        root.close();
    }

    function copyTextOrReport(text: string, emptyMsg: string): void {
        if (text.length === 0) {
            root.followModel.statusMessage = emptyMsg;
            root.reportMessage(emptyMsg);
            return;
        }
        root.followModel.statusMessage = "";
        Clipboard.copy(text);
    }

    function copyStream(): void {
        copyTextOrReport(root.followModel.textForAll(), qsTr("Nothing to copy"));
    }

    function copySelection(): void {
        copyTextOrReport(root.followModel.textForRange(root.minSelection, root.maxSelection), qsTr("Nothing to copy"));
    }

    function copyCurrentLine(): void {
        const idx = streamListView.currentIndex;
        if (idx < 0 || idx >= root.followModel.count) {
            copyTextOrReport("", qsTr("No line selected to copy"));
            return;
        }
        copyTextOrReport(root.followModel.textForRow(idx), qsTr("Selected line is empty"));
    }

    x: 2
    y: 1
    width: parent ? Math.max(20, parent.width - 4) : 76
    height: parent ? Math.max(10, parent.height - 3) : 20
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

    onTotalPacketCountChanged: {
        if (root.visible && root.liveCapture.capturing) {
            if (!liveRefreshTimer.running) {
                liveRefreshTimer.start();
            }
        }
    }

    onClosed: {
        liveRefreshTimer.stop();
        root.selectionAnchor = 0;
        root.selectionLead = 0;
        root.isSelecting = false;
        root.followModel.close();
    }

    Keys.onPressed: event => {
        if (root.followModel.loading && event.key !== Qt.Key_Escape && event.key !== Qt.Key_M) {
            event.accepted = true;
            return;
        }
        const shift = (event.modifiers & Qt.ShiftModifier) !== 0;
        const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
        const pageStep = Math.max(1, streamListView.height - 1);
        const cur = shift ? root.selectionLead : streamListView.currentIndex;

        if (event.key === Qt.Key_Escape) {
            if (root.hasMultiSelection) {
                root.clearMultiSelection();
            } else {
                root.close();
            }
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.applyFilterAndClose();
        } else if (event.key === Qt.Key_Y && shift) {
            root.copyCurrentLine();
        } else if (event.key === Qt.Key_Y || (event.key === Qt.Key_C && ctrl)) {
            if (root.hasMultiSelection) {
                root.copySelection();
            } else {
                root.copyStream();
            }
        } else if (event.key === Qt.Key_A && ctrl) {
            root.selectAllLines();
        } else if (event.key === Qt.Key_V) {
            if (root.hasMultiSelection) {
                root.clearMultiSelection();
            } else {
                root.startSelection(root.currentLineIndex);
            }
        } else if (event.key === Qt.Key_Up) {
            root.moveCursor(cur - 1, shift);
        } else if (event.key === Qt.Key_Down) {
            root.moveCursor(cur + 1, shift);
        } else if (event.key === Qt.Key_PageUp) {
            root.moveCursor(cur - pageStep, shift);
        } else if (event.key === Qt.Key_PageDown) {
            root.moveCursor(cur + pageStep, shift);
        } else if (event.key === Qt.Key_Home) {
            root.moveCursor(0, shift);
        } else if (event.key === Qt.Key_End) {
            root.moveCursor(Math.max(0, root.followModel.count - 1), shift);
        } else if (event.key === Qt.Key_M) {
            root.toggleMouseMode();
        } else if (event.key === Qt.Key_D || event.key === Qt.Key_Tab) {
            root.toggleDirection();
        } else if (event.key === Qt.Key_H) {
            root.toggleFormat();
        } else if (event.key === Qt.Key_BracketLeft || event.key === Qt.Key_Left) {
            root.prevStream();
        } else if (event.key === Qt.Key_BracketRight || event.key === Qt.Key_Right) {
            root.nextStream();
        } else if (event.key === Qt.Key_S || (event.key === Qt.Key_E && ctrl)) {
            root.toggleCapture();
        }
        // Modal key trap: consume all keys so background hotkeys never leak
        event.accepted = true;
    }

    Timer {
        id: liveRefreshTimer
        interval: 350
        repeat: false
        onTriggered: {
            if (root.visible && root.liveCapture.capturing) {
                root.followModel.refresh();
            }
        }
    }

    Connections {
        target: root.followModel
        function onStreamUpdated(isSameStream: bool, previousCount: int, newCount: int): void {
            if (!root.visible) {
                return;
            }
            if (isSameStream) {
                const prevBottom = Math.max(0, previousCount - streamListView.height);
                const wasAtBottom = (streamListView.currentIndex >= previousCount - 2) || (streamListView.contentY >= prevBottom);
                if (wasAtBottom && newCount > previousCount) {
                    streamListView.currentIndex = newCount - 1;
                    streamListView.contentY = Math.max(0, streamListView.contentHeight - streamListView.height);
                } else {
                    streamListView.currentIndex = Math.min(streamListView.currentIndex, Math.max(0, newCount - 1));
                }
            } else {
                streamListView.currentIndex = 0;
                root.selectionAnchor = 0;
                root.selectionLead = 0;
                root.isSelecting = false;
                streamListView.contentY = 0;
            }
        }
    }

    Connections {
        target: root.liveCapture
        function onCapturingChanged(): void {
            if (root.visible && !root.liveCapture.capturing) {
                liveRefreshTimer.stop();
                root.followModel.refresh();
            }
        }
    }

    Box {
        id: dialogBox
        anchors.fill: parent
        active: true
        color: Theme.bg
        heading: (root.followModel.proto.length > 0 ? qsTr("Follow %1 Stream").arg(root.followModel.proto) : qsTr("Follow Stream")) + (root.followModel.filter.length > 0 ? (" (" + root.followModel.filter + ")") : "")
        headingColor: Theme.accentCyan
        trailingTitle: root.followModel.loading ? qsTr("[Esc] Cancel") : (root.liveCapture.capturing ? qsTr("[S] Stop  [Esc] Close  [Enter] Apply") : (root.liveCapture.captureStopped && root.liveCapture.captureInterface.length > 0 ? qsTr("[S] Capture  [Esc] Close  [Enter] Apply") : qsTr("[Esc] Close  [Enter] Apply")))
        trailingTitleColor: Theme.accentAmber
        footerLeft: root.hasMultiSelection ? qsTr("←→: Stream  Y: Copy Sel (%1L)  ⇧Y: Line  Esc: Clear Sel  M: %2").arg(root.selectionCount).arg(root.nativeMouseMode ? qsTr("Native Mouse") : qsTr("App Mouse")) : qsTr("←→: Stream  Y: Copy Stream  ⇧Y: Line  ⇧↑↓: Select Lines  M: %1").arg(root.nativeMouseMode ? qsTr("Native Mouse") : qsTr("App Mouse"))
        footerLeftColor: Theme.textDim
        footerRight: root.followModel.loading ? qsTr("Loading stream…") : (root.followModel.statusMessage.length > 0 ? root.followModel.statusMessage : (root.hasMultiSelection ? qsTr("Selected %1 lines").arg(root.selectionCount) : (root.followModel.count > 0 ? qsTr("Line %1/%2").arg(streamListView.currentIndex + 1).arg(root.followModel.count) : "")))
        footerRightColor: root.followModel.statusMessage.length > 0 ? Theme.accentGreen : (root.hasMultiSelection ? Theme.accentAmber : Theme.hiFg)

        Column {
            id: headerArea
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                leftMargin: 1
                rightMargin: 1
            }

            Row {
                width: parent.width
                clip: true
                spacing: 2

                Text {
                    text: (root.followModel.clientEndpoint.length > 0 ? root.followModel.clientEndpoint : qsTr("Client")) + " ⇄ " + (root.followModel.serverEndpoint.length > 0 ? root.followModel.serverEndpoint : qsTr("Server"))
                    textFormat: Text.PlainText
                    color: Theme.textPrimary
                    bold: true
                }

                Text {
                    visible: headerArea.width >= LayoutMetrics.followHeaderClientWidth
                    text: "|"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: headerArea.width >= LayoutMetrics.followHeaderClientWidth
                    text: qsTr("Client: %1 B").arg(root.followModel.clientBytes)
                    textFormat: Text.PlainText
                    color: Theme.accentCyan
                }

                Text {
                    visible: headerArea.width >= LayoutMetrics.followHeaderServerWidth
                    text: qsTr("Server: %1 B").arg(root.followModel.serverBytes)
                    textFormat: Text.PlainText
                    color: Theme.accentAmber
                }

                Text {
                    visible: headerArea.width >= LayoutMetrics.followHeaderTotalWidth
                    text: qsTr("Total: %1 B").arg(root.followModel.totalBytes)
                    textFormat: Text.PlainText
                    color: Theme.textDim
                }
            }

            Row {
                width: parent.width
                clip: true
                spacing: 2

                Text {
                    text: root.followModel.direction === Wstui.FollowDirection.Both ? qsTr("Both Hosts") : (root.followModel.direction === Wstui.FollowDirection.ClientToServer ? qsTr("Client → Server") : qsTr("Server → Client"))
                    textFormat: Text.PlainText
                    color: Theme.hiFg
                    bold: true
                }

                Text {
                    text: "|"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    text: root.followModel.format === Wstui.FollowFormat.Ascii ? qsTr("ASCII") : qsTr("Hex Dump")
                    textFormat: Text.PlainText
                    color: Theme.hiFg
                    bold: true
                }

                Text {
                    text: "|"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    text: root.followModel.streamCount > 0 ? qsTr("Stream: %1 of %2").arg(root.followModel.streamId).arg(root.followModel.streamCount) : qsTr("Stream: %1").arg(root.followModel.streamId)
                    textFormat: Text.PlainText
                    color: Theme.accentCyan
                }

                Text {
                    visible: headerArea.width >= LayoutMetrics.followHeaderTotalWidth && root.liveCapture.capturing
                    text: qsTr("|  ● LIVE")
                    textFormat: Text.PlainText
                    color: Theme.accentGreen
                    bold: true
                }

                Text {
                    visible: headerArea.width >= LayoutMetrics.followHeaderMouseWidth
                    text: "|"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: headerArea.width >= LayoutMetrics.followHeaderMouseWidth
                    text: qsTr("Mouse: %1").arg(root.nativeMouseMode ? qsTr("Native") : qsTr("App"))
                    textFormat: Text.PlainText
                    color: root.nativeMouseMode ? Theme.accentGreen : Theme.hiFg
                    bold: true
                }
            }
        }

        Rectangle {
            anchors {
                left: parent.left
                right: parent.right
                top: headerArea.bottom
            }
            height: 1
            color: Theme.divLine
        }

        ListView {
            id: streamListView
            anchors {
                left: parent.left
                right: parent.right
                top: headerArea.bottom
                topMargin: 1
                bottom: parent.bottom
            }
            rightPadding: 1
            clip: true
            reuseItems: true
            focusPolicy: Qt.NoFocus
            model: root.followModel
            currentIndex: 0

            delegate: Item {
                id: lineDelegate
                required property int index
                required property string text
                required property bool isServer

                readonly property bool isCurrent: lineDelegate.index === streamListView.currentIndex
                readonly property bool isInMultiSelection: root.hasMultiSelection && lineDelegate.index >= root.minSelection && lineDelegate.index <= root.maxSelection

                width: Math.max(1, streamListView.width - streamListView.rightPadding)
                height: 1

                Rectangle {
                    anchors.fill: parent
                    color: (lineDelegate.isInMultiSelection || lineDelegate.isCurrent) ? Theme.selectedBg : "transparent"
                }

                Text {
                    anchors {
                        left: parent.left
                        right: parent.right
                        leftMargin: 1
                    }
                    textFormat: Text.PlainText
                    text: lineDelegate.text
                    color: lineDelegate.isInMultiSelection ? Theme.selectedFg : (lineDelegate.isServer ? Theme.accentAmber : Theme.accentCyan)
                    bold: lineDelegate.isInMultiSelection || lineDelegate.isCurrent
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    onPressed: mouse => {
                        if (mouse.modifiers & Qt.ShiftModifier) {
                            root.extendSelection(lineDelegate.index);
                        } else {
                            root.startSelection(lineDelegate.index);
                        }
                    }
                    onReleased: mouse => {
                        root.isSelecting = false;
                    }
                    onMouseYChanged: {
                        if (root.isSelecting && pressed) {
                            const targetIdx = Math.max(0, Math.min(root.followModel.count - 1, lineDelegate.index + mouseY));
                            root.extendSelection(targetIdx);
                        }
                    }
                }
            }
        }

        Text {
            anchors {
                left: parent.left
                top: headerArea.bottom
                leftMargin: 3
                topMargin: 2
            }
            visible: root.followModel.loading
            text: qsTr("Loading stream… Press Esc to cancel.")
            textFormat: Text.PlainText
            color: Theme.accentAmber
        }
    }
}
