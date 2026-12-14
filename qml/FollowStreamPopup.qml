// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

FocusScope {
    id: root

    required property CaptureController controller

    property int streamIndex: -1
    property int direction: Wstui.FollowDirection.Both
    property int format: Wstui.FollowFormat.Ascii
    property string proto: ""
    property int streamId: 0
    property int streamCount: 0
    property string currentFilter: ""
    property string clientEndpoint: ""
    property string serverEndpoint: ""
    property double clientBytes: 0
    property double serverBytes: 0
    property double totalBytes: 0
    property var streamLines: []
    readonly property int currentLineIndex: streamListView.currentIndex
    property bool valid: false
    readonly property bool loading: root.controller.followLoading
    property string statusMessage: ""
    property int selectionAnchor: 0
    property int selectionLead: 0
    readonly property int minSelection: Math.min(selectionAnchor, selectionLead)
    readonly property int maxSelection: Math.max(selectionAnchor, selectionLead)
    readonly property bool hasMultiSelection: selectionAnchor !== selectionLead
    readonly property int selectionCount: maxSelection - minSelection + 1
    property bool isSelecting: false
    property bool nativeMouseMode: false

    signal closed
    signal filterApplied(string filter)

    function closeStream(): void {
        liveRefreshTimer.stop();
        root.controller.closeFollowStream();
        root.streamLines = [];
        root.closed();
    }

    function loadStream(): void {
        root.statusMessage = "";
        root.valid = false;
        root.currentFilter = "";
        root.streamLines = [];
        root.selectionAnchor = 0;
        root.selectionLead = 0;
        root.isSelecting = false;
        if (root.streamIndex < 0) {
            root.proto = root.controller.selectedStreamProto;
        }
        root.controller.requestFollowStream(root.streamIndex, root.direction, root.format);
    }

    function refreshStream(): void {
        if (!root.visible) {
            return;
        }
        root.controller.refreshFollowStream(root.streamIndex, root.direction, root.format);
    }

    function toggleCapture(): void {
        if (root.controller.capturing) {
            root.controller.stopCapture();
        } else if (root.controller.captureStopped && root.controller.captureInterface.length > 0) {
            root.controller.restartCapture();
        }
    }

    function showStream(data: var): void {
        if (data && data.valid) {
            const isSameStream = root.valid && root.proto === (data.proto || "") && root.streamId === (data.streamId !== undefined ? data.streamId : 0);
            const prevLineCount = root.streamLines ? root.streamLines.length : 0;
            const wasAtBottom = (streamListView.currentIndex >= prevLineCount - 2) || (streamListView.contentY >= Math.max(0, streamListView.contentHeight - streamListView.height));
            const prevIndex = streamListView.currentIndex;
            const prevContentY = streamListView.contentY;

            root.valid = true;
            root.proto = data.proto || "";
            root.streamId = data.streamId !== undefined ? data.streamId : 0;
            root.streamIndex = root.streamId;
            root.streamCount = data.streamCount !== undefined ? data.streamCount : 0;
            root.currentFilter = data.filter || "";
            root.clientEndpoint = data.clientEndpoint || "";
            root.serverEndpoint = data.serverEndpoint || "";
            root.clientBytes = data.clientBytes !== undefined ? data.clientBytes : 0;
            root.serverBytes = data.serverBytes !== undefined ? data.serverBytes : 0;
            root.totalBytes = data.totalBytes !== undefined ? data.totalBytes : 0;
            root.streamLines = data.lines || [];

            if (isSameStream) {
                if (wasAtBottom && root.streamLines.length > prevLineCount) {
                    streamListView.currentIndex = root.streamLines.length - 1;
                    streamListView.contentY = Math.max(0, streamListView.contentHeight - streamListView.height);
                } else {
                    streamListView.currentIndex = Math.min(prevIndex, Math.max(0, root.streamLines.length - 1));
                    streamListView.contentY = prevContentY;
                }
            } else {
                streamListView.currentIndex = 0;
                root.selectionAnchor = 0;
                root.selectionLead = 0;
                root.isSelecting = false;
                streamListView.contentY = 0;
            }
        } else {
            const isLive = Boolean(data && data.isLiveUpdate);
            if (isLive && root.valid) {
                if (data && data.error) {
                    root.statusMessage = data.error;
                }
                return;
            }
            const errStreamId = (data && data.streamId !== undefined) ? data.streamId : -1;
            if (!root.valid || errStreamId < 0 || root.streamIndex === errStreamId) {
                root.valid = false;
                root.proto = "";
                root.currentFilter = "";
                root.clientEndpoint = "";
                root.serverEndpoint = "";
                root.clientBytes = 0;
                root.serverBytes = 0;
                root.totalBytes = 0;
                root.streamLines = [
                    {
                        text: (data && data.error) ? data.error : qsTr("No stream data available for selected packet"),
                        isServer: false,
                        packet: 0
                    }
                ];
                streamListView.currentIndex = 0;
                root.selectionAnchor = 0;
                root.selectionLead = 0;
                root.isSelecting = false;
            }
        }
    }

    function prevStream(): void {
        if (root.loading) {
            return;
        }
        if (root.streamIndex > 0) {
            root.streamIndex--;
            loadStream();
        }
    }

    function nextStream(): void {
        if (root.loading) {
            return;
        }
        if (root.streamCount <= 0 || root.streamIndex < root.streamCount - 1 || root.controller.capturing) {
            root.streamIndex++;
            loadStream();
        }
    }

    function toggleDirection(): void {
        if (root.loading) {
            return;
        }
        if (root.direction === Wstui.FollowDirection.Both) {
            root.direction = Wstui.FollowDirection.ClientToServer;
        } else if (root.direction === Wstui.FollowDirection.ClientToServer) {
            root.direction = Wstui.FollowDirection.ServerToClient;
        } else {
            root.direction = Wstui.FollowDirection.Both;
        }
        loadStream();
    }

    function toggleFormat(): void {
        if (root.loading) {
            return;
        }
        root.format = (root.format === Wstui.FollowFormat.Ascii) ? Wstui.FollowFormat.HexDump : Wstui.FollowFormat.Ascii;
        loadStream();
    }

    function moveCursor(targetIndex: int, extend: bool): void {
        if (!root.streamLines || root.streamLines.length === 0) {
            return;
        }
        const clamped = Math.max(0, Math.min(root.streamLines.length - 1, targetIndex));
        streamListView.currentIndex = clamped;
        root.selectionLead = clamped;
        if (!extend) {
            root.selectionAnchor = clamped;
        }
        if (clamped === 0) {
            streamListView.contentY = 0;
        } else if (clamped === root.streamLines.length - 1) {
            streamListView.contentY = Math.max(0, streamListView.contentHeight - streamListView.height);
        }
    }

    function startSelection(index: int): void {
        if (!root.streamLines || index < 0 || index >= root.streamLines.length) {
            return;
        }
        root.selectionAnchor = index;
        root.selectionLead = index;
        streamListView.currentIndex = index;
        root.isSelecting = true;
    }

    function extendSelection(index: int): void {
        if (!root.streamLines || index < 0 || index >= root.streamLines.length) {
            return;
        }
        root.selectionLead = index;
        streamListView.currentIndex = index;
    }

    function selectAllLines(): void {
        if (root.streamLines && root.streamLines.length > 0) {
            root.selectionAnchor = 0;
            root.selectionLead = root.streamLines.length - 1;
            streamListView.currentIndex = root.selectionLead;
            root.statusMessage = qsTr("Selected all %1 lines").arg(root.streamLines.length);
        }
    }

    function clearMultiSelection(): void {
        root.selectionAnchor = streamListView.currentIndex;
        root.selectionLead = streamListView.currentIndex;
        root.isSelecting = false;
        root.statusMessage = "";
    }

    function toggleMouseMode(): void {
        root.nativeMouseMode = !root.nativeMouseMode;
        root.statusMessage = root.nativeMouseMode ? qsTr("Native terminal mouse active (Shift+drag free selection)") : qsTr("App mouse active (line drag selection)");
    }

    function applyFilterAndClose(): void {
        if (root.loading || !root.valid) {
            return;
        }
        if (root.currentFilter.length > 0) {
            root.filterApplied(root.currentFilter);
        }
        root.closeStream();
    }

    function copyTextOrReport(text: string, emptyMsg: string): void {
        if (text.length === 0) {
            root.statusMessage = emptyMsg;
            root.controller.report(emptyMsg);
            return;
        }
        root.statusMessage = "";
        Clipboard.copy(text);
    }

    function copyStream(): void {
        if (!root.streamLines || root.streamLines.length === 0) {
            copyTextOrReport("", qsTr("Nothing to copy"));
            return;
        }
        const lines = root.streamLines.map(item => (item && item.text !== undefined) ? item.text : "");
        copyTextOrReport(lines.join("\n"), qsTr("Nothing to copy"));
    }

    function copySelection(): void {
        if (!root.streamLines || root.streamLines.length === 0) {
            copyTextOrReport("", qsTr("Nothing to copy"));
            return;
        }
        const selected = [];
        for (let i = root.minSelection; i <= root.maxSelection && i < root.streamLines.length; ++i) {
            const item = root.streamLines[i];
            selected.push((item && item.text !== undefined) ? item.text : "");
        }
        copyTextOrReport(selected.join("\n"), qsTr("Nothing to copy"));
    }

    function copyCurrentLine(): void {
        if (!root.streamLines || root.streamLines.length === 0 || streamListView.currentIndex < 0 || streamListView.currentIndex >= root.streamLines.length) {
            copyTextOrReport("", qsTr("No line selected to copy"));
            return;
        }
        const item = root.streamLines[streamListView.currentIndex];
        const text = (item && item.text !== undefined) ? item.text : "";
        copyTextOrReport(text, qsTr("Selected line is empty"));
    }

    focusPolicy: Qt.StrongFocus

    onVisibleChanged: {
        if (visible) {
            root.forceActiveFocus();
        } else {
            liveRefreshTimer.stop();
        }
    }

    Keys.onPressed: event => {
        if (root.loading && event.key !== Qt.Key_Escape && event.key !== Qt.Key_M) {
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
                root.closeStream();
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
            root.moveCursor((root.streamLines ? root.streamLines.length : 1) - 1, shift);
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
            if (root.visible && root.controller.capturing) {
                root.refreshStream();
            }
        }
    }

    Connections {
        target: root.controller
        function onFollowStreamReady(data: var): void {
            if (root.visible) {
                root.showStream(data);
            }
        }
        function onTotalCountChanged(): void {
            if (root.visible && root.controller.capturing) {
                if (!liveRefreshTimer.running) {
                    liveRefreshTimer.start();
                }
            }
        }
        function onCapturingChanged(): void {
            if (root.visible && !root.controller.capturing) {
                liveRefreshTimer.stop();
                root.refreshStream();
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            root.closeStream();
        }
    }

    Box {
        id: dialogBox
        anchors {
            fill: parent
            leftMargin: 2
            rightMargin: 2
            topMargin: 1
            bottomMargin: 1
        }
        active: true
        color: Theme.bg
        heading: (root.proto.length > 0 ? qsTr("Follow %1 Stream").arg(root.proto) : qsTr("Follow Stream")) + (root.currentFilter.length > 0 ? (" (" + root.currentFilter + ")") : "")
        headingColor: Theme.accentCyan
        trailingTitle: root.loading ? qsTr("[Esc] Cancel") : (root.controller.capturing ? qsTr("[S] Stop  [Esc] Close  [Enter] Apply") : (root.controller.captureStopped && root.controller.captureInterface.length > 0 ? qsTr("[S] Capture  [Esc] Close  [Enter] Apply") : qsTr("[Esc] Close  [Enter] Apply")))
        trailingTitleColor: Theme.accentAmber
        footerLeft: root.hasMultiSelection ? qsTr("←→: Stream  Y: Copy Sel (%1L)  ⇧Y: Line  Esc: Clear Sel  M: %2").arg(root.selectionCount).arg(root.nativeMouseMode ? qsTr("Native Mouse") : qsTr("App Mouse")) : qsTr("←→: Stream  Y: Copy Stream  ⇧Y: Line  ⇧↑↓: Select Lines  M: %1").arg(root.nativeMouseMode ? qsTr("Native Mouse") : qsTr("App Mouse"))
        footerLeftColor: Theme.textDim
        footerRight: root.loading ? qsTr("Loading stream…") : (root.statusMessage.length > 0 ? root.statusMessage : (root.hasMultiSelection ? qsTr("Selected %1 lines").arg(root.selectionCount) : (root.streamLines.length > 0 ? qsTr("Line %1/%2").arg(streamListView.currentIndex + 1).arg(root.streamLines.length) : "")))
        footerRightColor: root.statusMessage.length > 0 ? Theme.accentGreen : (root.hasMultiSelection ? Theme.accentAmber : Theme.hiFg)

        MouseArea {
            anchors.fill: parent
        }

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
                    text: (root.clientEndpoint.length > 0 ? root.clientEndpoint : qsTr("Client")) + " ⇄ " + (root.serverEndpoint.length > 0 ? root.serverEndpoint : qsTr("Server"))
                    textFormat: Text.PlainText
                    color: Theme.textPrimary
                    bold: true
                }

                Text {
                    visible: headerArea.width >= 55
                    text: "|"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: headerArea.width >= 55
                    text: qsTr("Client: %1 B").arg(root.clientBytes)
                    textFormat: Text.PlainText
                    color: Theme.accentCyan
                }

                Text {
                    visible: headerArea.width >= 70
                    text: qsTr("Server: %1 B").arg(root.serverBytes)
                    textFormat: Text.PlainText
                    color: Theme.accentAmber
                }

                Text {
                    visible: headerArea.width >= 85
                    text: qsTr("Total: %1 B").arg(root.totalBytes)
                    textFormat: Text.PlainText
                    color: Theme.textDim
                }
            }

            Row {
                width: parent.width
                clip: true
                spacing: 2

                Text {
                    text: root.direction === Wstui.FollowDirection.Both ? qsTr("Both Hosts") : (root.direction === Wstui.FollowDirection.ClientToServer ? qsTr("Client → Server") : qsTr("Server → Client"))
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
                    text: root.format === Wstui.FollowFormat.Ascii ? qsTr("ASCII") : qsTr("Hex Dump")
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
                    text: root.streamCount > 0 ? qsTr("Stream: %1 of %2").arg(root.streamId).arg(root.streamCount) : qsTr("Stream: %1").arg(root.streamId)
                    textFormat: Text.PlainText
                    color: Theme.accentCyan
                }

                Text {
                    visible: headerArea.width >= 85 && root.controller.capturing
                    text: qsTr("|  ● LIVE")
                    textFormat: Text.PlainText
                    color: Theme.accentGreen
                    bold: true
                }

                Text {
                    visible: headerArea.width >= 75
                    text: "|"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: headerArea.width >= 75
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
            model: root.streamLines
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
                            const targetIdx = Math.max(0, Math.min(root.streamLines.length - 1, lineDelegate.index + mouseY));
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
            visible: root.loading
            text: qsTr("Loading stream… Press Esc to cancel.")
            textFormat: Text.PlainText
            color: Theme.accentAmber
        }
    }
}
