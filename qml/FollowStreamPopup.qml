// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
import QtQml
import QmlTui
import WiresharkTerminal

FocusScope {
    id: root

    required property CaptureController controller
    signal closed()
    signal filterApplied(string filter)

    property int streamIndex: -1
    property int direction: 0
    property int format: 0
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
    property bool isSelecting: false
    property bool nativeMouseMode: false

    focusPolicy: Qt.StrongFocus

    function closeStream() {
        liveRefreshTimer.stop()
        root.controller.closeFollowStream()
        root.streamLines = []
        root.closed()
    }

    function loadStream() {
        root.statusMessage = ""
        root.valid = false
        root.currentFilter = ""
        root.streamLines = []
        root.selectionAnchor = 0
        root.selectionLead = 0
        root.isSelecting = false
        if (root.streamIndex < 0) {
            root.proto = root.controller.selectedStreamProto
        }
        root.controller.requestFollowStream(root.streamIndex, root.direction, root.format, false)
    }

    function refreshStream() {
        if (!root.visible) return
        root.controller.requestFollowStream(root.streamIndex, root.direction, root.format, true)
    }

    function toggleCapture() {
        if (root.controller.capturing) {
            root.controller.stopCapture()
        } else if (root.controller.captureStopped && root.controller.captureInterface.length > 0) {
            root.controller.restartCapture()
        }
    }

    Timer {
        id: liveRefreshTimer
        interval: 350
        repeat: false
        onTriggered: {
            if (root.visible && root.controller.capturing) {
                root.refreshStream()
            }
        }
    }

    onVisibleChanged: {
        if (visible) {
            root.forceActiveFocus()
        } else {
            liveRefreshTimer.stop()
        }
    }

    Connections {
        target: root.controller
        function onFollowStreamReady(data) {
            if (root.visible) root.showStream(data)
        }
        function onTotalCountChanged() {
            if (root.visible && root.controller.capturing) {
                if (!liveRefreshTimer.running) {
                    liveRefreshTimer.start()
                }
            }
        }
        function onCapturingChanged() {
            if (root.visible) {
                if (!root.controller.capturing) {
                    liveRefreshTimer.stop()
                    root.refreshStream()
                }
            }
        }
    }

    Keys.onPressed: event => {
        if (root.loading && event.key !== Qt.Key_Escape && event.key !== Qt.Key_M) {
            event.accepted = true
            return
        }
        if (event.key === Qt.Key_Escape) {
            if (root.hasMultiSelection) {
                root.clearMultiSelection()
            } else {
                root.closeStream()
            }
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.applyFilterAndClose()
        } else if (event.key === Qt.Key_Y && (event.modifiers & Qt.ShiftModifier)) {
            root.copyCurrentLine()
        } else if (event.key === Qt.Key_Y || ((event.key === Qt.Key_C) && (event.modifiers & Qt.ControlModifier))) {
            if (root.hasMultiSelection) {
                root.copySelection()
            } else {
                root.copyStream()
            }
        } else if ((event.key === Qt.Key_A) && (event.modifiers & Qt.ControlModifier)) {
            root.selectAllLines()
        } else if (event.key === Qt.Key_V) {
            if (root.hasMultiSelection) {
                root.clearMultiSelection()
            } else {
                root.startSelection(root.currentLineIndex)
            }
        } else if (event.key === Qt.Key_Up) {
            if (event.modifiers & Qt.ShiftModifier) {
                root.extendSelectionUp()
            } else {
                root.scrollUp()
            }
        } else if (event.key === Qt.Key_Down) {
            if (event.modifiers & Qt.ShiftModifier) {
                root.extendSelectionDown()
            } else {
                root.scrollDown()
            }
        } else if (event.key === Qt.Key_PageUp) {
            if (event.modifiers & Qt.ShiftModifier) {
                root.extendSelectionPageUp()
            } else {
                root.pageUp()
            }
        } else if (event.key === Qt.Key_PageDown) {
            if (event.modifiers & Qt.ShiftModifier) {
                root.extendSelectionPageDown()
            } else {
                root.pageDown()
            }
        } else if (event.key === Qt.Key_Home) {
            if (event.modifiers & Qt.ShiftModifier) {
                root.extendSelectionHome()
            } else {
                root.scrollToTop()
            }
        } else if (event.key === Qt.Key_End) {
            if (event.modifiers & Qt.ShiftModifier) {
                root.extendSelectionEnd()
            } else {
                root.scrollToBottom()
            }
        } else if (event.key === Qt.Key_M) {
            root.toggleMouseMode()
        } else if (event.key === Qt.Key_D || event.key === Qt.Key_Tab) {
            root.toggleDirection()
        } else if (event.key === Qt.Key_H) {
            root.toggleFormat()
        } else if (event.key === Qt.Key_BracketLeft || event.key === Qt.Key_Left) {
            root.prevStream()
        } else if (event.key === Qt.Key_BracketRight || event.key === Qt.Key_Right) {
            root.nextStream()
        } else if ((event.key === Qt.Key_S) || ((event.key === Qt.Key_E) && (event.modifiers & Qt.ControlModifier))) {
            root.toggleCapture()
        }
        // Modal key trap: consume all keys so background hotkeys never leak
        event.accepted = true
    }

    function showStream(data) {
        if (data && data.valid) {
            const isSameStream = (root.valid && root.proto === (data.proto || "") && root.streamId === (data.streamId !== undefined ? data.streamId : 0))
            const prevLineCount = root.streamLines ? root.streamLines.length : 0
            const wasAtBottom = (streamListView.currentIndex >= prevLineCount - 2) ||
                                (streamListView.contentY >= Math.max(0, streamListView.contentHeight - streamListView.height))
            const prevIndex = streamListView.currentIndex
            const prevContentY = streamListView.contentY

            root.valid = true
            root.proto = data.proto || ""
            root.streamId = data.streamId !== undefined ? data.streamId : 0
            root.streamIndex = root.streamId
            root.streamCount = data.streamCount !== undefined ? data.streamCount : 0
            root.currentFilter = data.filter || ""
            root.clientEndpoint = data.clientEndpoint || ""
            root.serverEndpoint = data.serverEndpoint || ""
            root.clientBytes = data.clientBytes !== undefined ? data.clientBytes : 0
            root.serverBytes = data.serverBytes !== undefined ? data.serverBytes : 0
            root.totalBytes = data.totalBytes !== undefined ? data.totalBytes : 0
            root.streamLines = data.lines || []

            if (isSameStream) {
                if (wasAtBottom && root.streamLines.length > prevLineCount) {
                    streamListView.currentIndex = root.streamLines.length - 1
                    streamListView.contentY = Math.max(0, streamListView.contentHeight - streamListView.height)
                } else {
                    streamListView.currentIndex = Math.min(prevIndex, Math.max(0, root.streamLines.length - 1))
                    streamListView.contentY = prevContentY
                }
            } else {
                streamListView.currentIndex = 0
                root.selectionAnchor = 0
                root.selectionLead = 0
                root.isSelecting = false
                streamListView.contentY = 0
            }
        } else {
            const isLive = Boolean(data && data.isLiveUpdate)
            if (isLive && root.valid) {
                if (data && data.error) {
                    root.statusMessage = data.error
                }
                return
            }
            const errStreamId = (data && data.streamId !== undefined) ? data.streamId : -1
            if (!root.valid || errStreamId < 0 || root.streamIndex === errStreamId) {
                root.valid = false
                root.proto = ""
                root.currentFilter = ""
                root.clientEndpoint = ""
                root.serverEndpoint = ""
                root.clientBytes = 0
                root.serverBytes = 0
                root.totalBytes = 0
                root.streamLines = [{
                    text: (data && data.error) ? data.error : qsTr("No stream data available for selected packet"),
                    isServer: false,
                    packet: 0
                }]
                streamListView.currentIndex = 0
                root.selectionAnchor = 0
                root.selectionLead = 0
                root.isSelecting = false
            }
        }
    }

    function prevStream() {
        if (root.loading) return
        if (root.streamIndex > 0) {
            root.streamIndex--
            loadStream()
        }
    }

    function nextStream() {
        if (root.loading) return
        if (root.streamCount <= 0 || root.streamIndex < root.streamCount - 1 || root.controller.capturing) {
            root.streamIndex++
            loadStream()
        }
    }

    function toggleDirection() {
        if (root.loading) return
        root.direction = (root.direction + 1) % 3
        loadStream()
    }

    function toggleFormat() {
        if (root.loading) return
        root.format = (root.format === 0 ? 1 : 0)
        loadStream()
    }

    function scrollUp() {
        if (!root.streamLines || root.streamLines.length === 0) return
        if (streamListView.currentIndex > 0) {
            streamListView.currentIndex--
            root.selectionAnchor = streamListView.currentIndex
            root.selectionLead = streamListView.currentIndex
        }
    }

    function scrollDown() {
        if (!root.streamLines || root.streamLines.length === 0) return
        if (streamListView.currentIndex < root.streamLines.length - 1) {
            streamListView.currentIndex++
            root.selectionAnchor = streamListView.currentIndex
            root.selectionLead = streamListView.currentIndex
        }
    }

    function pageUp() {
        if (!root.streamLines || root.streamLines.length === 0) return
        const step = Math.max(1, streamListView.height - 1)
        streamListView.currentIndex = Math.max(0, streamListView.currentIndex - step)
        root.selectionAnchor = streamListView.currentIndex
        root.selectionLead = streamListView.currentIndex
    }

    function pageDown() {
        if (!root.streamLines || root.streamLines.length === 0) return
        const step = Math.max(1, streamListView.height - 1)
        streamListView.currentIndex = Math.min(root.streamLines.length - 1, streamListView.currentIndex + step)
        root.selectionAnchor = streamListView.currentIndex
        root.selectionLead = streamListView.currentIndex
    }

    function scrollToTop() {
        if (!root.streamLines || root.streamLines.length === 0) return
        streamListView.currentIndex = 0
        root.selectionAnchor = 0
        root.selectionLead = 0
        streamListView.contentY = 0
    }

    function scrollToBottom() {
        if (root.streamLines && root.streamLines.length > 0) {
            streamListView.currentIndex = root.streamLines.length - 1
            root.selectionAnchor = streamListView.currentIndex
            root.selectionLead = streamListView.currentIndex
            streamListView.contentY = Math.max(0, streamListView.contentHeight - streamListView.height)
        }
    }

    function startSelection(index) {
        if (index < 0 || index >= root.streamLines.length) return
        root.selectionAnchor = index
        root.selectionLead = index
        streamListView.currentIndex = index
        root.isSelecting = true
    }

    function extendSelection(index) {
        if (index < 0 || index >= root.streamLines.length) return
        root.selectionLead = index
        streamListView.currentIndex = index
    }

    function extendSelectionUp() {
        if (root.selectionLead > 0) {
            root.selectionLead--
            streamListView.currentIndex = root.selectionLead
        }
    }

    function extendSelectionDown() {
        if (root.selectionLead < root.streamLines.length - 1) {
            root.selectionLead++
            streamListView.currentIndex = root.selectionLead
        }
    }

    function extendSelectionPageUp() {
        if (!root.streamLines || root.streamLines.length === 0) return
        const step = Math.max(1, streamListView.height - 1)
        root.selectionLead = Math.max(0, root.selectionLead - step)
        streamListView.currentIndex = root.selectionLead
    }

    function extendSelectionPageDown() {
        if (!root.streamLines || root.streamLines.length === 0) return
        const step = Math.max(1, streamListView.height - 1)
        root.selectionLead = Math.min(root.streamLines.length - 1, root.selectionLead + step)
        streamListView.currentIndex = root.selectionLead
    }

    function extendSelectionHome() {
        if (!root.streamLines || root.streamLines.length === 0) return
        root.selectionLead = 0
        streamListView.currentIndex = 0
    }

    function extendSelectionEnd() {
        if (root.streamLines && root.streamLines.length > 0) {
            root.selectionLead = root.streamLines.length - 1
            streamListView.currentIndex = root.selectionLead
        }
    }

    function selectAllLines() {
        if (root.streamLines && root.streamLines.length > 0) {
            root.selectionAnchor = 0
            root.selectionLead = root.streamLines.length - 1
            streamListView.currentIndex = root.selectionLead
            root.statusMessage = "Selected all " + root.streamLines.length + " lines"
        }
    }

    function clearMultiSelection() {
        root.selectionAnchor = streamListView.currentIndex
        root.selectionLead = streamListView.currentIndex
        root.isSelecting = false
        root.statusMessage = ""
    }

    function toggleMouseMode() {
        root.nativeMouseMode = !root.nativeMouseMode
        if (root.nativeMouseMode) {
            root.statusMessage = "Native terminal mouse active (Shift+drag free selection)"
        } else {
            root.statusMessage = "App mouse active (line drag selection)"
        }
    }

    function applyFilterAndClose() {
        if (root.loading || !root.valid) return
        if (root.currentFilter.length > 0) {
            root.filterApplied(root.currentFilter)
        }
        root.closeStream()
    }

    function copyStream() {
        if (!root.streamLines || root.streamLines.length === 0) {
            root.statusMessage = "Nothing to copy"
            root.controller.report("Nothing to copy")
            return
        }
        const lines = root.streamLines.map(item => (item && item.text !== undefined) ? item.text : "")
        const text = lines.join("\n")
        if (text.length === 0) {
            root.statusMessage = "Nothing to copy"
            root.controller.report("Nothing to copy")
            return
        }
        root.statusMessage = ""
        Clipboard.copy(text)
    }

    function copySelection() {
        if (!root.streamLines || root.streamLines.length === 0) {
            root.statusMessage = "Nothing to copy"
            root.controller.report("Nothing to copy")
            return
        }
        const minIdx = root.minSelection
        const maxIdx = root.maxSelection
        const selected = []
        for (let i = minIdx; i <= maxIdx && i < root.streamLines.length; ++i) {
            const item = root.streamLines[i]
            selected.push((item && item.text !== undefined) ? item.text : "")
        }
        const text = selected.join("\n")
        if (text.length === 0) {
            root.statusMessage = "Nothing to copy"
            root.controller.report("Nothing to copy")
            return
        }
        root.statusMessage = ""
        Clipboard.copy(text)
    }

    function copyCurrentLine() {
        if (!root.streamLines || root.streamLines.length === 0 ||
            streamListView.currentIndex < 0 || streamListView.currentIndex >= root.streamLines.length) {
            root.statusMessage = "No line selected to copy"
            root.controller.report("No line selected to copy")
            return
        }
        const item = root.streamLines[streamListView.currentIndex]
        const text = (item && item.text !== undefined) ? item.text : ""
        if (text.length > 0) {
            root.statusMessage = ""
            Clipboard.copy(text)
        } else {
            root.statusMessage = "Selected line is empty"
            root.controller.report("Selected line is empty")
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            root.closeStream()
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
        heading: "Follow " + (root.proto.length > 0 ? (root.proto + " Stream") : "Stream") + (root.currentFilter.length > 0 ? (" (" + root.currentFilter + ")") : "")
        headingColor: Theme.accentCyan
        trailingTitle: root.loading ? qsTr("[Esc] Cancel") : (root.controller.capturing ? "[S] Stop  [Esc] Close  [Enter] Apply" : (root.controller.captureStopped && root.controller.captureInterface.length > 0 ? "[S] Capture  [Esc] Close  [Enter] Apply" : "[Esc] Close  [Enter] Apply"))
        trailingTitleColor: Theme.accentAmber
        footerLeft: "←→: Stream  " + (root.hasMultiSelection ?
            ("Y: Copy Sel (" + (root.maxSelection - root.minSelection + 1) + "L)  ⇧Y: Line  Esc: Clear Sel  M: " + (root.nativeMouseMode ? "Native Mouse" : "App Mouse")) :
            ("Y: Copy Stream  ⇧Y: Line  ⇧↑↓: Select Lines  M: " + (root.nativeMouseMode ? "Native Mouse" : "App Mouse")))
        footerLeftColor: Theme.textDim
        footerRight: root.loading ? qsTr("Loading stream…") : root.statusMessage.length > 0 ?
            root.statusMessage :
            (root.hasMultiSelection ?
                ("Selected " + (root.maxSelection - root.minSelection + 1) + " lines") :
                (root.streamLines.length > 0 ? ("Line " + (streamListView.currentIndex + 1) + "/" + root.streamLines.length) : ""))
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
                    text: (root.clientEndpoint.length > 0 ? root.clientEndpoint : "Client") + " ⇄ " + (root.serverEndpoint.length > 0 ? root.serverEndpoint : "Server")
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
                    text: "Client: " + root.clientBytes + " B"
                    textFormat: Text.PlainText
                    color: Theme.accentCyan
                }

                Text {
                    visible: headerArea.width >= 70
                    text: "Server: " + root.serverBytes + " B"
                    textFormat: Text.PlainText
                    color: Theme.accentAmber
                }

                Text {
                    visible: headerArea.width >= 85
                    text: "Total: " + root.totalBytes + " B"
                    textFormat: Text.PlainText
                    color: Theme.textDim
                }
            }

            Row {
                width: parent.width
                clip: true
                spacing: 2

                Text {
                    text: (root.direction === 0 ? "Both Hosts" : (root.direction === 1 ? "Client → Server" : "Server → Client"))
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
                    text: (root.format === 0 ? "ASCII" : "Hex Dump")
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
                    text: "Stream: " + root.streamId + (root.streamCount > 0 ? (" of " + root.streamCount) : "")
                    textFormat: Text.PlainText
                    color: Theme.accentCyan
                }

                Text {
                    visible: headerArea.width >= 85 && root.controller.capturing
                    text: "|  ● LIVE"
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
                    text: "Mouse: " + (root.nativeMouseMode ? "Native" : "App")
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

                width: Math.max(1, streamListView.width - streamListView.rightPadding)
                height: 1

                readonly property bool isCurrent: lineDelegate.index === streamListView.currentIndex
                readonly property bool isInMultiSelection: root.hasMultiSelection && lineDelegate.index >= root.minSelection && lineDelegate.index <= root.maxSelection

                Rectangle {
                    anchors.fill: parent
                    color: (lineDelegate.isInMultiSelection || lineDelegate.isCurrent) ?
                           Theme.selectedBg : "transparent"
                }

                Text {
                    anchors {
                        left: parent.left
                        right: parent.right
                        leftMargin: 1
                    }
                    textFormat: Text.PlainText
                    text: lineDelegate.text
                    color: lineDelegate.isInMultiSelection ?
                           Theme.selectedFg :
                           (lineDelegate.isServer ? Theme.accentAmber : Theme.accentCyan)
                    bold: lineDelegate.isInMultiSelection || lineDelegate.isCurrent
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    onPressed: mouse => {
                        if (mouse.modifiers & Qt.ShiftModifier) {
                            root.extendSelection(lineDelegate.index)
                        } else {
                            root.startSelection(lineDelegate.index)
                        }
                    }
                    onReleased: mouse => {
                        root.isSelecting = false
                    }
                    onMouseYChanged: {
                        if (root.isSelecting && pressed) {
                            const targetIdx = Math.max(0, Math.min(root.streamLines.length - 1, lineDelegate.index + mouseY))
                            root.extendSelection(targetIdx)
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
