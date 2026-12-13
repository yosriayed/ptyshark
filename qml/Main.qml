// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
import QtQml
import QmlTui
import WiresharkTerminal

Terminal {
    id: root

    required property CaptureController controller
    readonly property bool fits: width >= 80 && height >= 24

    property bool showPackets: true
    property bool showDetails: true
    property bool showBytes: true
    property bool settingsOpen: false
    property bool followStreamOpen: false
    property bool following: true
    property Item preFollowPane: null

    color: Theme.bg
    mouseReporting: !root.controller.noMouse && (!root.followStreamOpen || !followStreamPopup.nativeMouseMode)

    function roleValue(map, role) {
        return map ? map[role] : undefined
    }

    function activePane() {
        if (packets.activeFocus) return packets
        if (protocol.activeFocus) return protocol
        if (bytes.activeFocus) return bytes
        return null
    }

    function copyContextual() {
        let text = ""
        if (packets.activeFocus) {
            text = root.controller.selectedPacketSummary()
        } else if (protocol.activeFocus) {
            const itemText = root.roleValue(protocol.currentItemData, "text")
            if (itemText) {
                text = itemText
            }
        } else if (bytes.activeFocus) {
            text = root.controller.selectedBytesHex()
        } else {
            text = root.controller.selectedPacketSummary()
        }

        if (text && text.length > 0) {
            Clipboard.copy(text)
        } else {
            root.controller.report("Nothing selected to copy")
        }
    }

    function visiblePanes() {
        const list = []
        if (root.showPackets) list.push(packets)
        if (root.showDetails) list.push(protocol)
        if (root.showBytes) list.push(bytes)
        return list
    }

    function focusFirstVisiblePane() {
        const panes = visiblePanes()
        if (panes.length > 0) focusPane(panes[0])
    }

    function ensurePaneFocus() {
        if (root.controller.interfacePickerOpen || root.settingsOpen || root.followStreamOpen) return
        if (!activePane() && !filterBar.isFilterActive) {
            focusFirstVisiblePane()
        }
    }

    function restorePane(pane) {
        if (pane && visiblePanes().indexOf(pane) !== -1) {
            focusPane(pane)
        } else {
            focusFirstVisiblePane()
        }
    }

    function focusPane(item) {
        if (root.controller.interfacePickerOpen || root.settingsOpen || root.followStreamOpen) return
        filterBar.isFilterActive = (item === filterBar.filterInputItem)
        packets.focus = (item === packets && root.showPackets)
        protocol.focus = (item === protocol && root.showDetails)
        bytes.focus = (item === bytes && root.showBytes)
        if (filterBar.isFilterActive) {
            filterBar.openFilter()
        }
    }

    function cycleFocus(backwards) {
        const panes = visiblePanes()
        if (panes.length === 0) return
        let current = panes.findIndex(item => item.activeFocus)
        if (current < 0) {
            focusPane(panes[0])
            return
        }
        let next = (current + (backwards ? panes.length - 1 : 1)) % panes.length
        focusPane(panes[next])
    }

    function togglePane(paneNumber) {
        if (paneNumber === 1) {
            if (root.showPackets && !root.showDetails && !root.showBytes) return
            root.showPackets = !root.showPackets
            if (root.showPackets) {
                focusPane(packets)
            } else if (packets.activeFocus) {
                cycleFocus(false)
            }
        } else if (paneNumber === 2) {
            if (root.showDetails && !root.showPackets && !root.showBytes) return
            root.showDetails = !root.showDetails
            if (root.showDetails) {
                focusPane(protocol)
            } else if (protocol.activeFocus) {
                cycleFocus(false)
            }
        } else if (paneNumber === 3) {
            if (root.showBytes && !root.showPackets && !root.showDetails) return
            root.showBytes = !root.showBytes
            if (root.showBytes) {
                focusPane(bytes)
            } else if (bytes.activeFocus) {
                cycleFocus(false)
            }
        }
    }

    function jumpToNewest() {
        if (root.controller.visibleCount > 0) {
            root.controller.selectRow(root.controller.visibleCount - 1)
            root.following = true
        }
    }

    function toggleFollowing() {
        if (root.following) {
            root.following = false
        } else {
            jumpToNewest()
        }
    }

    function followProtocol() {
        root.controller.followProtocol()
    }

    function followStream() {
        root.controller.followStream()
    }

    function openFollowStream() {
        if (root.controller.selectedRow >= 0) {
            root.preFollowPane = root.activePane()
            root.followStreamOpen = true
            followStreamPopup.streamIndex = -1
            followStreamPopup.loadStream()
        }
    }

    Timer {
        id: followThrottleTimer
        interval: 50
        repeat: false
        onTriggered: {
            if (root.controller.capturing && root.following && root.controller.visibleCount > 0) {
                root.controller.selectRow(root.controller.visibleCount - 1)
            }
        }
    }

    Keys.priority: Keys.BeforeItem
    Keys.onPressed: event => {
        if (root.followStreamOpen) {
            event.accepted = true
            return
        }
        if (event.key === Qt.Key_1 && !filterBar.isFilterActive) {
            root.togglePane(1)
        } else if (event.key === Qt.Key_2 && !filterBar.isFilterActive) {
            root.togglePane(2)
        } else if (event.key === Qt.Key_3 && !filterBar.isFilterActive) {
            root.togglePane(3)
        } else if ((event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) && !filterBar.isFilterActive) {
            cycleFocus(event.key === Qt.Key_Backtab || (event.modifiers & Qt.ShiftModifier) !== 0)
        } else if (((event.key === Qt.Key_Slash) || ((event.key === Qt.Key_F) && (event.modifiers & Qt.ControlModifier))) && !filterBar.isFilterActive) {
            filterBar.openFilter()
        } else if (((event.key === Qt.Key_Y) || ((event.key === Qt.Key_C) && (event.modifiers & Qt.ControlModifier))) && !filterBar.isFilterActive) {
            root.copyContextual()
        } else if (((event.key === Qt.Key_S) || ((event.key === Qt.Key_E) && (event.modifiers & Qt.ControlModifier))) && !filterBar.isFilterActive) {
            root.controller.toggleCapture()
        } else if ((event.key === Qt.Key_I) && !filterBar.isFilterActive) {
            root.controller.setInterfacePickerOpen(true)
        } else if ((event.key === Qt.Key_F) && !(event.modifiers & Qt.ControlModifier) && !filterBar.isFilterActive) {
            root.toggleFollowing()
        } else if ((event.key === Qt.Key_G) && !filterBar.isFilterActive) {
            root.jumpToNewest()
        } else if ((event.key === Qt.Key_Right) && (event.modifiers & Qt.ShiftModifier) && !filterBar.isFilterActive) {
            root.openFollowStream()
        } else if ((event.key === Qt.Key_Right) && !filterBar.isFilterActive) {
            root.followStream()
        } else if ((event.key === Qt.Key_Left) && !filterBar.isFilterActive && packets.activeFocus && root.controller.filter.length > 0) {
            root.controller.clearFilter()
        } else if ((event.key === Qt.Key_O || event.key === Qt.Key_F2) && !filterBar.isFilterActive) {
            root.settingsOpen = true
        } else if ((event.key === Qt.Key_C) && !(event.modifiers & Qt.ControlModifier) && !filterBar.isFilterActive) {
            root.controller.clearFilter()
        } else if ((event.key === Qt.Key_Q) && !filterBar.isFilterActive) {
            Qt.quit()
        } else if (event.key === Qt.Key_Escape) {
            if (filterBar.isFilterActive) {
                filterBar.closeFilter()
                root.focusFirstVisiblePane()
            } else if (root.controller.filter.length > 0) {
                root.controller.clearFilter()
            } else {
                return
            }
        } else {
            return
        }
        event.accepted = true
    }

    // Small terminal fallback
    Text {
        visible: !root.fits
        width: root.width
        text: qsTr("Resize terminal to at least 80 x 24. Q: quit")
        textFormat: Text.PlainText
        color: Theme.accentAmber
    }

    // Cockpit UI
    Item {
        id: cockpit
        anchors.fill: parent
        anchors.bottomMargin: 1
        visible: root.fits
        onVisibleChanged: {
            if (visible) {
                root.ensurePaneFocus()
            }
        }

        readonly property bool wideLayout: root.width >= 148

        ColumnLayout {
            id: mainPanes
            anchors.fill: parent
            spacing: 0
            visible: !root.followStreamOpen
            onVisibleChanged: {
                if (visible) {
                    root.restorePane(root.preFollowPane)
                    root.preFollowPane = null
                }
            }

            // 1. Top HeaderBar
            HeaderBar {
                id: headerBar
                Layout.fillWidth: true
                Layout.preferredHeight: 3
                controller: root.controller
                following: root.following
            }

            // 2. Display Filter Bar (Wireshark-style top filter bar)
            FilterBar {
                id: filterBar
                Layout.fillWidth: true
                Layout.preferredHeight: 3
                controller: root.controller
                suggestionsPopup: filterSuggestions
                onFilterAccepted: filterText => {
                    root.controller.applyFilter(filterText)
                    root.focusFirstVisiblePane()
                }
                onFilterCancelled: {
                    root.focusFirstVisiblePane()
                }
            }

            // 3. Packets Table Box
            Box {
                id: packetsBox
                visible: root.showPackets
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 5
                Layout.verticalStretch: 48
                active: packets.activeFocus
                heading: "1 Packet List"
                badge: {
                    if (root.controller.capturing) {
                        return root.following ? "[Following]" : "[Scrolled]"
                    }
                    return "[Table]"
                }
                badgeColor: {
                    if (root.controller.capturing) {
                        return root.following ? Theme.accentGreen : Theme.accentAmber
                    }
                    return Theme.accentCyan
                }
                trailingTitle: root.controller.selectedFrame > 0 ? ("Frame #" + root.controller.selectedFrame) : ""
                trailingTitleColor: Theme.accentCyan
                footerLeft: {
                    if (root.controller.status.length > 0) return root.controller.status
                    const stream = root.controller.selectedStream
                    let text = "▲▼ Select"
                    if (stream.length > 0) {
                        text += "  ► " + stream + "  ⇧► Follow"
                    }
                    if (root.controller.filter.length > 0) {
                        text += "  ◄ Clear"
                    } else if (root.controller.logPath.length > 0) {
                        text += "  Log: " + root.controller.logPath
                    }
                    return text
                }
                footerLeftColor: Theme.textDim
                footerRight: root.controller.visibleCount > 0 ? ((root.controller.selectedRow >= 0 ? (root.controller.selectedRow + 1) : 0) + "/" + root.controller.visibleCount + " pkts") : ""
                footerRightColor: Theme.hiFg

                TableView {
                    id: packets
                    objectName: "packets"
                    anchors.fill: parent
                    model: root.controller.packets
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
                    selectedRow: root.controller.selectedRow
                    columns: root.controller.columns(packetsBox.width)

                    Keys.priority: Keys.BeforeItem
                    Keys.onUpPressed: event => {
                        if (selectedRow <= 0) {
                            event.accepted = true
                        }
                    }
                    Keys.onRightPressed: event => {
                        if ((event.modifiers & Qt.ShiftModifier) !== 0) {
                            root.openFollowStream()
                        } else {
                            root.followStream()
                        }
                        event.accepted = true
                    }
                    Keys.onLeftPressed: event => {
                        if (root.controller.filter.length > 0) {
                            root.controller.clearFilter()
                            event.accepted = true
                        }
                    }

                    onSelectedRowChanged: {
                        if (selectedRow < 0) return
                        if (selectedRow !== root.controller.selectedRow && !root.controller.busy) {
                            bytes.contentY = 0
                            root.controller.selectRow(selectedRow)
                            if (root.controller.capturing && root.controller.visibleCount > 0) {
                                root.following = (selectedRow === root.controller.visibleCount - 1)
                            }
                        }
                    }

                    Connections {
                        target: root.controller
                        function onVisibleCountChanged() {
                            if (root.controller.capturing && root.following && root.controller.visibleCount > 0) {
                                if (!followThrottleTimer.running) {
                                    followThrottleTimer.restart()
                                }
                            }
                        }
                        function onCapturingChanged() {
                            if (root.controller.capturing) {
                                root.following = true
                                if (root.controller.visibleCount > 0) {
                                    root.controller.selectRow(root.controller.visibleCount - 1)
                                }
                            } else {
                                followThrottleTimer.stop()
                                if (root.following && root.controller.visibleCount > 0) {
                                    root.controller.selectRow(root.controller.visibleCount - 1)
                                }
                            }
                        }
                    }
                }
            }

            // 4. Bottom Panes (Details + Bytes): side-by-side when wide, stacked when narrow
            Item {
                id: bottomPanes

                readonly property bool splitSideBySide: cockpit.wideLayout && root.showDetails && root.showBytes
                readonly property bool splitStacked: !cockpit.wideLayout && root.showDetails && root.showBytes
                readonly property int bytesSplitWidth: Math.min(76, Math.max(0, width - 50))
                readonly property int detailsSplitHeight: Math.max(0, Math.floor(height / 2))

                visible: root.showDetails || root.showBytes
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: splitStacked ? 6 : 3
                Layout.verticalStretch: 52

                // Packet Details Box
                Box {
                    id: detailsBox
                    visible: root.showDetails
                    x: 0
                    y: 0
                    width: bottomPanes.splitSideBySide ? (bottomPanes.width - bottomPanes.bytesSplitWidth) : bottomPanes.width
                    height: bottomPanes.splitStacked ? bottomPanes.detailsSplitHeight : bottomPanes.height
                    active: protocol.activeFocus
                    heading: "2 Packet Details"
                    badge: "[Tree]"
                    trailingTitle: root.controller.selectedFrame > 0 ? ("Frame #" + root.controller.selectedFrame) : ""
                    trailingTitleColor: Theme.accentCyan

                    TreeView {
                        id: protocol
                        objectName: "protocol"
                        anchors.fill: parent
                        model: root.controller.protocol
                        textColor: Theme.textPrimary
                        selectionColor: Theme.selectedBg
                        selectedTextColor: Theme.selectedFg

                        function updateHighlight() {
                            if (bytes.syncingByte) return
                            const data = protocol.currentItemData
                            const fieldStart = root.roleValue(data, "fieldStart")
                            const fieldLength = root.roleValue(data, "fieldLength")
                            if (fieldStart !== undefined && fieldLength !== undefined && fieldLength > 0 && fieldStart >= 0) {
                                root.controller.selectField(fieldStart, fieldLength)
                                const targetLine = Math.floor(fieldStart / 16)
                                if (targetLine < bytes.contentY || targetLine >= bytes.contentY + bytes.height) {
                                    bytes.contentY = Math.max(0, targetLine - 1)
                                }
                            } else {
                                root.controller.clearFieldSelection()
                            }
                        }

                        onCurrentItemDataChanged: updateHighlight()
                        onCurrentIndexChanged: updateHighlight()
                    }
                }

                // Hex / ASCII Bytes Box
                Box {
                    id: bytesBox
                    visible: root.showBytes
                    x: bottomPanes.splitSideBySide ? detailsBox.width : 0
                    y: bottomPanes.splitStacked ? detailsBox.height : 0
                    width: bottomPanes.splitSideBySide ? bottomPanes.bytesSplitWidth : bottomPanes.width
                    height: bottomPanes.splitStacked ? Math.max(0, bottomPanes.height - detailsBox.height) : bottomPanes.height
                    active: bytes.activeFocus
                    heading: "3 Packet Bytes"
                    badge: bytesBox.width >= 75 ? "[Hex / ASCII]" : ""
                    trailingTitle: {
                        if (root.controller.byteCount <= 0) return ""
                        let str = ""
                        if (root.controller.selectedByte >= 0) {
                            str += "Byte #" + root.controller.selectedByte
                        }
                        if (root.controller.fieldLength > 0 && root.controller.fieldStart >= 0) {
                            str += (str ? " -> [" : "[") + root.controller.fieldStart + ".." +
                                   (root.controller.fieldStart + root.controller.fieldLength - 1) + " (" +
                                   root.controller.fieldLength + " B)]"
                        }
                        return str ? str : (root.controller.byteCount + " B")
                    }
                    trailingTitleColor: root.controller.fieldLength > 0 ? Theme.accentCyan : Theme.accentAmber
                    footerLeft: bytesBox.width >= 70 ? "Offset   00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f   ASCII" : "Hex / ASCII"
                    footerLeftColor: Theme.textDim

                    ScrollView {
                        id: bytes
                        objectName: "bytes"
                        anchors.fill: parent
                        rightPadding: 1
                        focusPolicy: Qt.StrongFocus
                        clip: true

                        property bool syncingByte: false

                        function byteOffsetFromPos(clickX, clickY) {
                            const row = clickY + bytes.contentY
                            if (row < 0) return -1
                            let byteInRow = -1
                            // Hex area: cols 8 to 55 (16 byte pairs: "%02x ")
                            if (clickX >= 8 && clickX < 56) {
                                const withinHex = clickX - 8
                                byteInRow = Math.floor(withinHex / 3)
                            }
                            // ASCII area: cols 57 to 72 (16 ascii chars)
                            else if (clickX >= 57 && clickX < 73) {
                                byteInRow = clickX - 57
                            }
                            if (byteInRow < 0 || byteInRow >= 16) return -1
                            const offset = row * 16 + byteInRow
                            if (offset >= 0 && offset < root.controller.byteCount) {
                                return offset
                            }
                            return -1
                        }

                        function activateByte(offset) {
                            if (offset < 0 || offset >= root.controller.byteCount) return
                            syncingByte = true
                            root.controller.selectByte(offset)
                            const index = root.controller.findFieldAtOffset(offset)
                            protocol.expandToIndex(index)
                            syncingByte = false
                            protocol.updateHighlight()
                            const line = Math.floor(offset / 16)
                            if (line < bytes.contentY) {
                                bytes.contentY = Math.max(0, line - 1)
                            } else if (line >= bytes.contentY + bytes.height) {
                                bytes.contentY = Math.max(0, Math.min(line, line - bytes.height + 2))
                            }
                        }

                        Keys.onPressed: event => {
                            const current = root.controller.selectedByte >= 0 ? root.controller.selectedByte : 0
                            if (event.key === Qt.Key_Right && !(event.modifiers & Qt.ShiftModifier)) {
                                activateByte(Math.min(root.controller.byteCount - 1, current + 1))
                                event.accepted = true
                            } else if (event.key === Qt.Key_Left) {
                                activateByte(Math.max(0, current - 1))
                                event.accepted = true
                            } else if (event.key === Qt.Key_Down) {
                                activateByte(Math.min(root.controller.byteCount - 1, current + 16))
                                event.accepted = true
                            } else if (event.key === Qt.Key_Up) {
                                activateByte(Math.max(0, current - 16))
                                event.accepted = true
                            } else if (event.key === Qt.Key_PageDown) {
                                const step = Math.max(1, bytes.height - 2) * 16
                                activateByte(Math.min(root.controller.byteCount - 1, current + step))
                                event.accepted = true
                            } else if (event.key === Qt.Key_PageUp) {
                                const step = Math.max(1, bytes.height - 2) * 16
                                activateByte(Math.max(0, current - step))
                                event.accepted = true
                            } else if (event.key === Qt.Key_Home) {
                                activateByte(0)
                                event.accepted = true
                            } else if (event.key === Qt.Key_End) {
                                activateByte(Math.max(0, root.controller.byteCount - 1))
                                event.accepted = true
                            }
                        }

                        Text {
                            id: bytesText
                            text: root.showBytes ? root.controller.bytes : ""
                            color: Theme.textPrimary
                            textFormat: Text.AnsiText
                        }
                    }

                    MouseArea {
                        id: bytesMouseArea
                        anchors.fill: bytes

                        function handlePointer(px, py) {
                            bytes.focus = true
                            const offset = bytes.byteOffsetFromPos(px, py)
                            if (offset >= 0) {
                                bytes.activateByte(offset)
                            }
                        }

                        onPressed: event => {
                            handlePointer(event.x, event.y)
                            event.accepted = true
                        }
                        onMouseXChanged: {
                            if (pressed) handlePointer(mouseX, mouseY)
                        }
                        onMouseYChanged: {
                            if (pressed) handlePointer(mouseX, mouseY)
                        }
                        onWheel: event => {
                            if (event.wheelDeltaY > 0 || event.nativeButton === 64) {
                                bytes.contentY = Math.max(0, bytes.contentY - 1)
                                event.accepted = true
                            } else if (event.wheelDeltaY < 0 || event.nativeButton === 65) {
                                const maxScroll = Math.max(0, Math.ceil(root.controller.byteCount / 16) - bytes.height)
                                bytes.contentY = Math.min(maxScroll, bytes.contentY + 1)
                                event.accepted = true
                            }
                        }
                    }
                }
            }
        }

        // 5. Autocomplete Suggestions Overlay (kept outside ColumnLayout)
        FilterSuggestionsPopup {
            id: filterSuggestions
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                topMargin: headerBar.height + filterBar.height
            }
            height: Math.min(
                Math.max(3, cockpit.height - headerBar.height - filterBar.height - 2),
                Math.min(9, Math.max(3, (suggestions ? suggestions.length : 0) + 2)))
            onSuggestionAccepted: (text, tStart, tLen) => {
                filterBar.applySuggestion(text, tStart, tLen)
            }
        }
    }

    // 6. Bottom Shortcut Bar
    BottomBar {
        id: bottomBar
        visible: root.fits
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        z: 100
        controller: root.controller
        isFilterActive: filterBar.isFilterActive
        isPickerActive: root.controller.interfacePickerOpen
        isSettingsActive: root.settingsOpen
        isFollowStreamActive: root.followStreamOpen
        followStreamHasMultiSelection: followStreamPopup.hasMultiSelection
        followStreamMultiCount: followStreamPopup.maxSelection - followStreamPopup.minSelection + 1
        followStreamNativeMouse: followStreamPopup.nativeMouseMode
        following: root.following
        onFollowToggled: root.toggleFollowing()
        onFollowStreamClicked: root.followStream()
        onFollowStreamDialogClicked: root.openFollowStream()
        onFilterClicked: root.focusPane(filterBar.filterInputItem)
        onFilterApplyClicked: {
            root.controller.applyFilter(filterBar.filterInputItem.text)
            root.focusFirstVisiblePane()
        }
        onFilterCancelClicked: {
            filterBar.closeFilter()
            root.focusFirstVisiblePane()
        }
        onPickerStartClicked: interfacePicker.selectCurrent()
        onPickerCancelClicked: {
            root.controller.setInterfacePickerOpen(false)
        }
        onCopyClicked: root.copyContextual()
        onFollowStreamCopyClicked: {
            if (followStreamPopup.hasMultiSelection) {
                followStreamPopup.copySelection()
            } else {
                followStreamPopup.copyStream()
            }
        }
        onFollowStreamCopyLineClicked: followStreamPopup.copyCurrentLine()
        onFollowStreamToggleMouseClicked: followStreamPopup.toggleMouseMode()
        onFollowStreamNextClicked: followStreamPopup.nextStream()
        onFollowStreamCaptureClicked: followStreamPopup.toggleCapture()
        onFollowStreamCloseClicked: {
            if (followStreamPopup.hasMultiSelection) {
                followStreamPopup.clearMultiSelection()
            } else {
                followStreamPopup.closeStream()
            }
        }
        onSettingsClicked: root.settingsOpen = true
        onSettingsCloseClicked: {
            root.settingsOpen = false
        }
    }

    // 7. Interface Picker Modal Overlay
    InterfacePicker {
        id: interfacePicker
        controller: root.controller
        onClosed: {
            root.controller.setInterfacePickerOpen(false)
            Qt.callLater(root.ensurePaneFocus)
        }
    }

    // 8. Settings Modal Overlay
    SettingsPopup {
        id: settingsPopup
        controller: root.controller
        onClosed: {
            root.settingsOpen = false
            Qt.callLater(root.ensurePaneFocus)
        }
    }

    // 9. Follow Stream Modal Overlay
    FollowStreamPopup {
        id: followStreamPopup
        anchors.fill: parent
        anchors.bottomMargin: 1
        visible: root.followStreamOpen
        controller: root.controller
        onClosed: {
            root.followStreamOpen = false
        }
        onFilterApplied: flt => {
            root.controller.applyFilter(flt)
        }
    }

    // 10. Copy Toast Notification Overlay
    Rectangle {
        id: copyToast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2
        property string toastText: ""
        visible: toastTimer.running && !root.settingsOpen && !root.controller.interfacePickerOpen
        z: 999
        width: Math.min(root.width - 4, toastRow.implicitWidth + 4)
        height: 3
        color: Theme.bg
        border.color: Theme.accentGreen
        border.style: Border.Rounded

        Row {
            id: toastRow
            anchors.centerIn: parent
            spacing: 1
            Text {
                text: "✓"
                textFormat: Text.PlainText
                color: Theme.accentGreen
                bold: true
            }
            Text {
                text: copyToast.toastText
                textFormat: Text.PlainText
                color: Theme.textPrimary
                bold: true
            }
        }

        Timer {
            id: toastTimer
            interval: 2000
            repeat: false
        }

        function show(msg) {
            toastText = msg
            toastTimer.restart()
        }
    }

    Connections {
        target: root.controller
        function onInterfacePickerOpenChanged() {
            if (root.controller.interfacePickerOpen) {
                interfacePicker.openPicker()
            } else {
                interfacePicker.close()
                Qt.callLater(root.ensurePaneFocus)
            }
        }
        function onThemeChanged() {
            if (Theme.currentTheme !== root.controller.theme) {
                Theme.currentTheme = root.controller.theme
            }
        }
    }

    Connections {
        target: Clipboard
        function onCopyRequested(text: string) {
            if (!text || text.length === 0) return
            let preview = text.trim()
            if (preview.indexOf("\n") !== -1) {
                const lineCount = text.split("\n").length
                copyToast.show("Copied to clipboard (" + lineCount + " lines)")
            } else {
                if (preview.length > 25) {
                    preview = preview.substring(0, 22) + "..."
                }
                copyToast.show(preview.length > 0 ? ("Copied to clipboard: " + preview) : "Copied to clipboard")
            }
        }
    }

    Component.onCompleted: {
        Theme.currentTheme = root.controller.theme
        if (root.controller.interfacePickerOpen) {
            interfacePicker.openPicker()
        } else {
            root.focusFirstVisiblePane()
        }
    }

    onSettingsOpenChanged: {
        if (root.settingsOpen) {
            settingsPopup.openPopup()
        } else {
            settingsPopup.close()
            Qt.callLater(root.ensurePaneFocus)
        }
    }
}
