// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import QmlTui.Dock
import WiresharkTerminal

Terminal {
    id: root

    required property CaptureController controller
    readonly property bool fits: width >= 80 && height >= 24

    property bool followStreamOpen: false
    property bool following: true
    property string preFollowPaneId: ""
    property bool workspaceReady: false
    property bool applyingLayout: false

    function roleValue(map: var, role: string): var {
        return map ? map[role] : undefined;
    }

    function activePaneItem(): Item {
        if (packets.activeFocus) {
            return packets;
        }
        if (protocol.activeFocus) {
            return protocol;
        }
        if (bytes.activeFocus) {
            return bytes;
        }
        return null;
    }

    function activePaneId(): string {
        if (packets.activeFocus) {
            return "packets";
        }
        if (protocol.activeFocus) {
            return "details";
        }
        if (bytes.activeFocus) {
            return "bytes";
        }
        return workspace.activePane ? workspace.activePane.paneId : "";
    }

    function anyModalOpen(): bool {
        return root.controller.interfacePickerOpen || settingsPopup.visible || root.followStreamOpen;
    }

    function copyContextual(): void {
        let text = "";
        if (packets.activeFocus) {
            text = root.controller.selectedPacketSummary();
        } else if (protocol.activeFocus) {
            const itemText = root.roleValue(protocol.currentItemData, "text");
            if (itemText) {
                text = itemText;
            }
        } else if (bytes.activeFocus) {
            text = root.controller.selectedBytesHex();
        } else {
            text = root.controller.selectedPacketSummary();
        }

        if (text && text.length > 0) {
            Clipboard.copy(text);
        } else {
            root.controller.report(qsTr("Nothing selected to copy"));
        }
    }

    function focusFirstVisiblePane(): void {
        if (anyModalOpen()) {
            return;
        }
        filterBar.isFilterActive = false;
        const ids = workspace.visiblePaneIds();
        if (ids.length > 0) {
            workspace.focusPane(ids[0]);
        } else {
            workspace.focusPane("packets");
        }
    }

    function ensurePaneFocus(): void {
        if (anyModalOpen()) {
            return;
        }
        if (workspace.resizeMode || filterBar.isFilterActive) {
            return;
        }
        if (!activePaneItem()) {
            if (workspace.activePane && workspace.activePane.docked && workspace.activePane.visible) {
                workspace.focusPane(workspace.activePane);
            } else {
                focusFirstVisiblePane();
            }
        }
    }

    function restorePane(paneId: string): void {
        if (anyModalOpen()) {
            return;
        }
        filterBar.isFilterActive = false;
        if (paneId && paneId.length > 0 && workspace.visiblePaneIds().indexOf(paneId) !== -1) {
            workspace.focusPane(paneId);
        } else {
            focusFirstVisiblePane();
        }
    }

    function focusPane(item: Item): void {
        if (anyModalOpen()) {
            return;
        }
        if (item === filterBar.filterInputItem) {
            filterBar.openFilter();
            return;
        }
        filterBar.isFilterActive = false;
        if (item === packets) {
            workspace.focusPane("packets");
        } else if (item === protocol) {
            workspace.focusPane("details");
        } else if (item === bytes) {
            workspace.focusPane("bytes");
        }
    }

    function cycleFocus(backwards: bool): void {
        if (anyModalOpen()) {
            return;
        }
        if (!activePaneItem()) {
            focusFirstVisiblePane();
            return;
        }
        if (backwards) {
            workspace.focusPreviousPane();
        } else {
            workspace.focusNextPane();
        }
    }

    function togglePane(paneNumber: int): void {
        const paneId = paneNumber === 1 ? "packets" : (paneNumber === 2 ? "details" : "bytes");
        const pane = workspace.findPane(paneId);
        if (!pane) {
            return;
        }
        if (!pane.docked) {
            workspace.reopenPane(paneId, workspace.activePane, Dock.Bottom);
            return;
        }
        if (workspace.compactStacked) {
            workspace.focusPane(paneId);
            return;
        }
        const collapsed = workspace.collapsedPaneIds().indexOf(paneId) !== -1;
        root.applyingLayout = true;
        if (collapsed) {
            workspace.setPaneCollapsed(paneId, false);
            workspace.focusPane(paneId);
        } else if (workspace.visiblePaneIds().indexOf(paneId) === -1) {
            // Pane is docked as an inactive tab in a visible tab group; bring it forward.
            workspace.focusPane(paneId);
        } else {
            workspace.setPaneCollapsed(paneId, true);
        }
        root.applyingLayout = false;
    }

    function buildPresetLayoutJson(preset: int, wide: bool, keepCollapsed: bool, activeId: string): string {
        const collapsedSet = keepCollapsed ? workspace.collapsedPaneIds() : [];
        const isCollapsed = id => collapsedSet.indexOf(id) !== -1;
        const leaf = id => ({
                    type: "leaf",
                    panes: [id],
                    currentPaneId: id,
                    tabBarPolicy: "auto",
                    collapsed: isCollapsed(id)
                });

        let tree;
        if (preset === Wstui.LayoutPreset.Columns) {
            tree = {
                type: "split",
                orientation: "horizontal",
                ratio: 0.42,
                ratioUserSet: true,
                first: leaf("packets"),
                second: {
                    type: "split",
                    orientation: "horizontal",
                    ratio: 0.48,
                    ratioUserSet: true,
                    first: leaf("details"),
                    second: leaf("bytes")
                }
            };
        } else if (preset === Wstui.LayoutPreset.Stacked) {
            tree = {
                type: "split",
                orientation: "vertical",
                ratio: 0.46,
                ratioUserSet: true,
                first: leaf("packets"),
                second: {
                    type: "split",
                    orientation: "vertical",
                    ratio: 0.5,
                    ratioUserSet: false,
                    first: leaf("details"),
                    second: leaf("bytes")
                }
            };
        } else if (preset === Wstui.LayoutPreset.Tabbed) {
            tree = {
                type: "split",
                orientation: "vertical",
                ratio: 0.52,
                ratioUserSet: true,
                first: leaf("packets"),
                second: {
                    type: "leaf",
                    groupId: "inspectGroup",
                    panes: ["details", "bytes"],
                    currentPaneId: activeId === "bytes" ? "bytes" : "details",
                    tabBarPolicy: "always",
                    collapsed: false
                }
            };
        } else {
            tree = {
                type: "split",
                orientation: "vertical",
                ratio: 0.48,
                ratioUserSet: true,
                first: leaf("packets"),
                second: {
                    type: "split",
                    orientation: wide ? "horizontal" : "vertical",
                    ratio: 0.5,
                    ratioUserSet: false,
                    first: leaf("details"),
                    second: leaf("bytes")
                }
            };
        }

        return JSON.stringify({
            version: 1,
            activePaneId: (activeId && activeId.length > 0) ? activeId : "packets",
            zoomedPaneId: "",
            root: tree
        });
    }

    function applyLayoutPreset(preset: int): void {
        const curActive = activePaneId();
        const hadFocus = activePaneItem() !== null;
        root.applyingLayout = true;
        const json = buildPresetLayoutJson(preset, cockpit.wideLayout, false, curActive);
        workspace.restoreLayout(json);
        root.applyingLayout = false;
        if (preset === Wstui.LayoutPreset.Auto) {
            root.controller.resetLayout();
        } else {
            root.controller.layoutPreset = preset;
            root.controller.layout = workspace.saveLayout();
        }
        if (hadFocus) {
            workspace.focusPane(curActive && curActive.length > 0 ? curActive : "packets");
        }
    }

    function persistCustomLayout(): void {
        if (!root.workspaceReady || root.applyingLayout) {
            return;
        }
        root.controller.layoutPreset = Wstui.LayoutPreset.Custom;
        root.controller.layout = workspace.saveLayout();
    }

    function jumpToNewest(): void {
        if (root.controller.visibleCount > 0) {
            root.controller.selectRow(root.controller.visibleCount - 1);
            root.following = true;
        }
    }

    function toggleFollowing(): void {
        if (root.following) {
            root.following = false;
        } else {
            jumpToNewest();
        }
    }

    function followStream(): void {
        root.controller.followStream();
    }

    function openFollowStream(): void {
        if (root.controller.selectedRow >= 0) {
            root.preFollowPaneId = root.activePaneId();
            root.followStreamOpen = true;
            followStreamPopup.streamIndex = -1;
            followStreamPopup.loadStream();
        }
    }

    color: Theme.bg
    mouseReporting: !root.controller.noMouse && (!root.followStreamOpen || !followStreamPopup.nativeMouseMode)

    Component.onCompleted: {
        if (root.controller.layout.length > 0) {
            root.applyingLayout = true;
            if (!workspace.restoreLayout(root.controller.layout)) {
                root.controller.resetLayout();
            }
            root.applyingLayout = false;
        }
        Qt.callLater(() => {
            root.workspaceReady = true;
            if (root.controller.interfacePickerOpen) {
                interfacePicker.openPicker();
            } else {
                root.ensurePaneFocus();
            }
        });
    }

    Component.onDestruction: {
        if (root.workspaceReady && root.controller.layoutPreset === Wstui.LayoutPreset.Custom) {
            root.controller.layout = workspace.saveLayout();
        }
        root.controller.flushSettings();
    }

    Keys.priority: Keys.BeforeItem
    Keys.onPressed: event => {
        if (!root.fits && event.key === Qt.Key_Q) {
            Qt.quit();
            event.accepted = true;
            return;
        }
        if (root.followStreamOpen) {
            event.accepted = true;
            return;
        }
        if (workspace.resizeMode) {
            event.accepted = true;
            return;
        }
        const alt = (event.modifiers & Qt.AltModifier) !== 0;
        const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
        const shift = (event.modifiers & Qt.ShiftModifier) !== 0;

        if (event.key === Qt.Key_0 && alt && !ctrl && !filterBar.isFilterActive) {
            root.applyLayoutPreset(Wstui.LayoutPreset.Auto);
            root.controller.report(qsTr("Layout reset to Auto (default)"));
        } else if (alt) {
            // Let DockKeymap handle Alt+* workspace shortcuts cleanly.
            return;
        } else if (event.key === Qt.Key_1 && !ctrl && !filterBar.isFilterActive) {
            root.togglePane(1);
        } else if (event.key === Qt.Key_2 && !ctrl && !filterBar.isFilterActive) {
            root.togglePane(2);
        } else if (event.key === Qt.Key_3 && !ctrl && !filterBar.isFilterActive) {
            root.togglePane(3);
        } else if (event.key === Qt.Key_Z && !ctrl && !filterBar.isFilterActive) {
            workspace.toggleZoom();
        } else if ((event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) && !filterBar.isFilterActive) {
            cycleFocus(event.key === Qt.Key_Backtab || shift);
        } else if ((event.key === Qt.Key_Slash || (event.key === Qt.Key_F && ctrl)) && !filterBar.isFilterActive) {
            filterBar.openFilter();
        } else if ((event.key === Qt.Key_Y || (event.key === Qt.Key_C && ctrl)) && !filterBar.isFilterActive) {
            root.copyContextual();
        } else if ((event.key === Qt.Key_S || (event.key === Qt.Key_E && ctrl)) && !filterBar.isFilterActive) {
            root.controller.toggleCapture();
        } else if (event.key === Qt.Key_I && !ctrl && !filterBar.isFilterActive) {
            root.controller.interfacePickerOpen = true;
        } else if (event.key === Qt.Key_F && !ctrl && !filterBar.isFilterActive) {
            root.toggleFollowing();
        } else if (event.key === Qt.Key_G && !ctrl && !filterBar.isFilterActive) {
            root.jumpToNewest();
        } else if (event.key === Qt.Key_Right && shift && !filterBar.isFilterActive) {
            root.openFollowStream();
        } else if (event.key === Qt.Key_Right && !filterBar.isFilterActive) {
            root.followStream();
        } else if ((event.key === Qt.Key_O || event.key === Qt.Key_F2) && !ctrl && !filterBar.isFilterActive) {
            settingsPopup.openPopup();
        } else if (event.key === Qt.Key_C && !ctrl && !filterBar.isFilterActive) {
            root.controller.clearFilter();
        } else if (event.key === Qt.Key_Q && !filterBar.isFilterActive) {
            Qt.quit();
        } else if (event.key === Qt.Key_Escape) {
            if (filterBar.isFilterActive) {
                filterBar.closeFilter();
                root.focusFirstVisiblePane();
            } else if (workspace.zoomedPane !== null) {
                workspace.toggleZoom();
            } else if (root.controller.filter.length > 0) {
                root.controller.clearFilter();
            } else {
                return;
            }
        } else {
            return;
        }
        event.accepted = true;
    }

    Binding {
        target: Theme
        property: "currentTheme"
        value: root.controller.theme
    }

    DockPalette {
        id: dockPalette
        borderColor: Theme.border
        activeBorderColor: Theme.borderFocus
        hoverBorderColor: Theme.hiFg
        resizeBorderColor: Theme.accentAmber
        titleColor: Theme.title
        activeTitleColor: Theme.accentCyan
        tabActiveFg: Theme.selectedFg
        tabActiveBg: Theme.selectedBg
        tabInactiveFg: Theme.textDim
        tabInactiveBg: "transparent"
        badgeFg: Theme.accentAmber
        badgeBg: "transparent"
        surfaceBg: "transparent"
        headerBg: "transparent"
        activeHeaderBg: "transparent"
        handleColor: Theme.border
        activeHandleColor: Theme.accentAmber
    }

    Timer {
        id: followThrottleTimer
        interval: 50
        repeat: false
        onTriggered: {
            if (root.controller.capturing && root.following && root.controller.visibleCount > 0) {
                root.controller.selectRow(root.controller.visibleCount - 1);
            }
        }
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

        readonly property bool wideLayout: root.width >= 148

        anchors.fill: parent
        anchors.bottomMargin: 1
        visible: root.fits

        onVisibleChanged: {
            if (visible) {
                root.ensurePaneFocus();
            }
        }

        onWideLayoutChanged: {
            if (root.workspaceReady && root.controller.layoutPreset === Wstui.LayoutPreset.Auto) {
                const curActive = root.activePaneId();
                const hadFocus = root.activePaneItem() !== null;
                root.applyingLayout = true;
                workspace.restoreLayout(root.buildPresetLayoutJson(Wstui.LayoutPreset.Auto, cockpit.wideLayout, true, curActive));
                root.applyingLayout = false;
                if (hadFocus) {
                    workspace.focusPane(curActive && curActive.length > 0 ? curActive : "packets");
                }
            }
        }

        ColumnLayout {
            id: mainPanes
            anchors.fill: parent
            spacing: 0
            visible: !root.followStreamOpen

            onVisibleChanged: {
                if (visible) {
                    root.restorePane(root.preFollowPaneId);
                    root.preFollowPaneId = "";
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

            // 2. Display Filter Bar (Wireshark-style top filter bar + status footer)
            FilterBar {
                id: filterBar
                Layout.fillWidth: true
                Layout.preferredHeight: 3
                controller: root.controller
                suggestionsPopup: filterSuggestions
                footerLeft: {
                    if (root.controller.status.length > 0) {
                        return root.controller.status;
                    }
                    const stream = root.controller.selectedStream;
                    let text = qsTr("▲▼ Select");
                    if (stream.length > 0) {
                        text += qsTr("  ► %1  ⇧► Follow").arg(stream);
                    }
                    if (root.controller.filter.length > 0) {
                        text += qsTr("  ◄ Clear");
                    } else if (root.controller.logPath.length > 0) {
                        text += qsTr("  Log: %1").arg(root.controller.logPath);
                    }
                    return text;
                }
                footerLeftColor: Theme.textDim
                footerRight: {
                    if (workspace.resizeMode) {
                        return qsTr("[RESIZE: Arrows/HJKL · Enter/Esc Done]");
                    }
                    if (workspace.zoomedPane !== null) {
                        return qsTr("[ZOOM: %1 · Z/Esc]").arg(workspace.zoomedPane.title);
                    }
                    if (root.controller.visibleCount > 0) {
                        return qsTr("%1/%2 pkts").arg(root.controller.selectedRow >= 0 ? (root.controller.selectedRow + 1) : 0).arg(root.controller.visibleCount);
                    }
                    return "";
                }
                footerRightColor: workspace.resizeMode ? Theme.accentAmber : (workspace.zoomedPane !== null ? Theme.accentCyan : Theme.hiFg)

                onFilterAccepted: filterText => {
                    root.controller.applyFilter(filterText);
                    root.focusFirstVisiblePane();
                }
                onFilterCancelled: {
                    root.focusFirstVisiblePane();
                }
            }

            // 3. Tiled & Resizable 3-Pane Workspace (Packet List, Details, Bytes)
            DockWorkspace {
                id: workspace
                objectName: "workspace"
                Layout.fillWidth: true
                Layout.fillHeight: true
                palette: dockPalette
                borderStyle: Dock.Rounded
                outerBorder: true
                headerMode: Dock.InlineBorder
                narrowPolicy: Dock.AutoCollapse
                collapsedIndicator: Dock.BottomBar
                interactive: !root.controller.noMouse
                hoverEnabled: false
                dragDockingEnabled: !root.controller.noMouse
                liveResize: true
                resizeStep: 2
                animationDuration: 0

                onLayoutChanged: {
                    if (root.workspaceReady && !root.applyingLayout) {
                        root.persistCustomLayout();
                    }
                }

                onResizeModeChanged: {
                    if (!workspace.resizeMode && root.workspaceReady && !root.applyingLayout) {
                        root.persistCustomLayout();
                    }
                }

                DockKeymap {
                    id: dockKeymap
                    target: workspace
                    preset: DockKeymap.AltArrows
                    enabled: root.fits && !filterBar.isFilterActive && !root.controller.interfacePickerOpen && !settingsPopup.visible && !root.followStreamOpen
                }

                DockSplit {
                    id: rootSplit
                    orientation: Qt.Vertical
                    ratio: 0.48

                    // Pane 1: Packet List
                    DockPane {
                        id: packetsPane
                        objectName: "packetsPane"
                        paneId: "packets"
                        title: qsTr("1 Packet List")
                        closable: false
                        preferredFocusItem: packets
                        Split.minimumHeight: 4
                        Split.minimumWidth: 24
                        Split.collapsible: true
                        Split.collapsePriority: 0

                        headerTrailing: Row {
                            spacing: 0

                            Text {
                                text: root.controller.capturing ? (root.following ? qsTr(" [Following] ") : qsTr(" [Scrolled] ")) : qsTr(" [Table] ")
                                textFormat: Text.PlainText
                                color: root.controller.capturing ? (root.following ? Theme.accentGreen : Theme.accentAmber) : Theme.accentCyan
                            }

                            Text {
                                visible: root.controller.selectedFrame > 0
                                text: qsTr("Frame #%1 ").arg(root.controller.selectedFrame)
                                textFormat: Text.PlainText
                                color: Theme.accentCyan
                            }
                        }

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
                            columns: root.controller.columns(packetsPane.width + 2)

                            Keys.priority: Keys.BeforeItem
                            Keys.onUpPressed: event => {
                                if ((event.modifiers & Qt.AltModifier) !== 0) {
                                    return;
                                }
                                if (selectedRow <= 0) {
                                    event.accepted = true;
                                }
                            }
                            Keys.onRightPressed: event => {
                                if ((event.modifiers & Qt.AltModifier) !== 0) {
                                    return;
                                }
                                if ((event.modifiers & Qt.ShiftModifier) !== 0) {
                                    root.openFollowStream();
                                } else {
                                    root.followStream();
                                }
                                event.accepted = true;
                            }
                            Keys.onLeftPressed: event => {
                                if ((event.modifiers & Qt.AltModifier) !== 0) {
                                    return;
                                }
                                if (root.controller.filter.length > 0) {
                                    root.controller.clearFilter();
                                    event.accepted = true;
                                }
                            }

                            onSelectedRowChanged: {
                                if (selectedRow < 0) {
                                    return;
                                }
                                if (selectedRow !== root.controller.selectedRow && !root.controller.busy) {
                                    bytes.contentY = 0;
                                    root.controller.selectRow(selectedRow);
                                    if (root.controller.capturing && root.controller.visibleCount > 0) {
                                        root.following = (selectedRow === root.controller.visibleCount - 1);
                                    }
                                }
                            }

                            Connections {
                                target: root.controller
                                function onBusyChanged(): void {
                                    if (!root.controller.busy && packets.selectedRow >= 0 && packets.selectedRow !== root.controller.selectedRow && packets.selectedRow < root.controller.visibleCount) {
                                        root.controller.selectRow(packets.selectedRow);
                                    }
                                }
                                function onVisibleCountChanged(): void {
                                    if (root.controller.capturing && root.following && root.controller.visibleCount > 0) {
                                        if (!followThrottleTimer.running) {
                                            followThrottleTimer.restart();
                                        }
                                    }
                                }
                                function onCapturingChanged(): void {
                                    if (root.controller.capturing) {
                                        root.following = true;
                                        if (root.controller.visibleCount > 0) {
                                            root.controller.selectRow(root.controller.visibleCount - 1);
                                        }
                                    } else {
                                        followThrottleTimer.stop();
                                        if (root.following && root.controller.visibleCount > 0) {
                                            root.controller.selectRow(root.controller.visibleCount - 1);
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Bottom Panes (Details + Bytes): side-by-side when wide, stacked when narrow
                    DockSplit {
                        id: bottomSplit
                        orientation: cockpit.wideLayout ? Qt.Horizontal : Qt.Vertical
                        Split.fillHeight: true
                        Split.minimumHeight: 4

                        // Pane 2: Packet Details
                        DockPane {
                            id: detailsPane
                            objectName: "detailsPane"
                            paneId: "details"
                            title: qsTr("2 Packet Details")
                            closable: false
                            preferredFocusItem: protocol
                            Split.fillWidth: true
                            Split.minimumWidth: 36
                            Split.minimumHeight: 3
                            Split.collapsible: true
                            Split.collapsePriority: 1

                            headerTrailing: Row {
                                spacing: 0

                                Text {
                                    text: qsTr(" [Tree] ")
                                    textFormat: Text.PlainText
                                    color: Theme.accentAmber
                                }

                                Text {
                                    visible: root.controller.selectedFrame > 0
                                    text: qsTr("Frame #%1 ").arg(root.controller.selectedFrame)
                                    textFormat: Text.PlainText
                                    color: Theme.accentCyan
                                }
                            }

                            TreeView {
                                id: protocol
                                objectName: "protocol"

                                function updateHighlight(): void {
                                    if (bytes.syncingByte) {
                                        return;
                                    }
                                    const data = protocol.currentItemData;
                                    const fieldStart = root.roleValue(data, "fieldStart");
                                    const fieldLength = root.roleValue(data, "fieldLength");
                                    if (fieldStart !== undefined && fieldLength !== undefined && fieldLength > 0 && fieldStart >= 0) {
                                        root.controller.selectField(fieldStart, fieldLength);
                                        const targetLine = Math.floor(fieldStart / 16);
                                        if (targetLine < bytes.contentY || targetLine >= bytes.contentY + bytes.height) {
                                            bytes.contentY = Math.max(0, targetLine - 1);
                                        }
                                    } else {
                                        root.controller.clearFieldSelection();
                                    }
                                }

                                anchors.fill: parent
                                model: root.controller.protocol
                                textColor: Theme.textPrimary
                                selectionColor: Theme.selectedBg
                                selectedTextColor: Theme.selectedFg

                                Keys.priority: Keys.BeforeItem
                                Keys.onRightPressed: event => {
                                    if ((event.modifiers & Qt.AltModifier) !== 0) {
                                        return;
                                    }
                                    if ((event.modifiers & Qt.ShiftModifier) !== 0) {
                                        root.openFollowStream();
                                        event.accepted = true;
                                    }
                                }

                                onCurrentItemDataChanged: updateHighlight()
                                onCurrentIndexChanged: updateHighlight()
                            }
                        }

                        // Pane 3: Hex / ASCII Packet Bytes
                        DockPane {
                            id: bytesPane
                            objectName: "bytesPane"
                            paneId: "bytes"
                            title: qsTr("3 Packet Bytes")
                            closable: false
                            preferredFocusItem: bytes
                            Split.preferredWidth: 76
                            Split.minimumWidth: 30
                            Split.minimumHeight: 3
                            Split.collapsible: true
                            Split.collapsePriority: 2

                            headerTrailing: Row {
                                spacing: 0

                                Text {
                                    visible: bytesPane.width >= 72
                                    text: qsTr(" [Hex / ASCII] ")
                                    textFormat: Text.PlainText
                                    color: Theme.accentAmber
                                }

                                Text {
                                    readonly property string summary: {
                                        if (root.controller.byteCount <= 0) {
                                            return "";
                                        }
                                        let str = "";
                                        if (root.controller.selectedByte >= 0) {
                                            str += qsTr("Byte #%1").arg(root.controller.selectedByte);
                                        }
                                        if (root.controller.fieldLength > 0 && root.controller.fieldStart >= 0) {
                                            str += (str ? " -> [" : "[") + root.controller.fieldStart + ".." + (root.controller.fieldStart + root.controller.fieldLength - 1) + " (" + root.controller.fieldLength + " B)]";
                                        }
                                        return str ? str : qsTr("%1 B").arg(root.controller.byteCount);
                                    }
                                    visible: summary.length > 0
                                    text: (bytesPane.width >= 72 ? "" : " ") + summary + " "
                                    textFormat: Text.PlainText
                                    color: root.controller.fieldLength > 0 ? Theme.accentCyan : Theme.accentAmber
                                }
                            }

                            Item {
                                anchors.fill: parent

                                Text {
                                    id: bytesHeader
                                    anchors {
                                        left: parent.left
                                        right: parent.right
                                        top: parent.top
                                    }
                                    height: visible ? 1 : 0
                                    visible: bytesPane.height >= 3
                                    clip: true
                                    text: bytesPane.width >= 70 ? qsTr("Offset  00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f  ASCII") : qsTr("Hex / ASCII")
                                    textFormat: Text.PlainText
                                    color: Theme.textDim
                                }

                                ScrollView {
                                    id: bytes
                                    objectName: "bytes"

                                    property bool syncingByte: false

                                    function byteOffsetFromPos(clickX: int, clickY: int): int {
                                        const row = clickY + bytes.contentY;
                                        if (row < 0) {
                                            return -1;
                                        }
                                        let byteInRow = -1;
                                        // Hex area: cols 8 to 55 (16 byte pairs: "%02x ")
                                        if (clickX >= 8 && clickX < 56) {
                                            const withinHex = clickX - 8;
                                            byteInRow = Math.floor(withinHex / 3);
                                        } else if (clickX >= 57 && clickX < 73) {
                                            // ASCII area: cols 57 to 72 (16 ascii chars)
                                            byteInRow = clickX - 57;
                                        }
                                        if (byteInRow < 0 || byteInRow >= 16) {
                                            return -1;
                                        }
                                        const offset = row * 16 + byteInRow;
                                        if (offset >= 0 && offset < root.controller.byteCount) {
                                            return offset;
                                        }
                                        return -1;
                                    }

                                    function activateByte(offset: int): void {
                                        if (offset < 0 || offset >= root.controller.byteCount) {
                                            return;
                                        }
                                        syncingByte = true;
                                        try {
                                            root.controller.selectByte(offset);
                                            const index = root.controller.findFieldAtOffset(offset);
                                            protocol.expandToIndex(index);
                                        } finally {
                                            syncingByte = false;
                                        }
                                        protocol.updateHighlight();
                                        const line = Math.floor(offset / 16);
                                        if (line < bytes.contentY) {
                                            bytes.contentY = Math.max(0, line - 1);
                                        } else if (line >= bytes.contentY + bytes.height) {
                                            bytes.contentY = Math.max(0, Math.min(line, line - bytes.height + 2));
                                        }
                                    }

                                    anchors {
                                        left: parent.left
                                        right: parent.right
                                        top: bytesHeader.bottom
                                        bottom: parent.bottom
                                    }
                                    rightPadding: 1
                                    focusPolicy: Qt.StrongFocus
                                    clip: true

                                    Keys.onPressed: event => {
                                        if ((event.modifiers & Qt.AltModifier) !== 0) {
                                            return;
                                        }
                                        const current = root.controller.selectedByte >= 0 ? root.controller.selectedByte : 0;
                                        if (event.key === Qt.Key_Right && !(event.modifiers & Qt.ShiftModifier)) {
                                            activateByte(Math.min(root.controller.byteCount - 1, current + 1));
                                            event.accepted = true;
                                        } else if (event.key === Qt.Key_Left) {
                                            activateByte(Math.max(0, current - 1));
                                            event.accepted = true;
                                        } else if (event.key === Qt.Key_Down) {
                                            activateByte(Math.min(root.controller.byteCount - 1, current + 16));
                                            event.accepted = true;
                                        } else if (event.key === Qt.Key_Up) {
                                            activateByte(Math.max(0, current - 16));
                                            event.accepted = true;
                                        } else if (event.key === Qt.Key_PageDown) {
                                            const step = Math.max(1, bytes.height - 2) * 16;
                                            activateByte(Math.min(root.controller.byteCount - 1, current + step));
                                            event.accepted = true;
                                        } else if (event.key === Qt.Key_PageUp) {
                                            const step = Math.max(1, bytes.height - 2) * 16;
                                            activateByte(Math.max(0, current - step));
                                            event.accepted = true;
                                        } else if (event.key === Qt.Key_Home) {
                                            activateByte(0);
                                            event.accepted = true;
                                        } else if (event.key === Qt.Key_End) {
                                            activateByte(Math.max(0, root.controller.byteCount - 1));
                                            event.accepted = true;
                                        }
                                    }

                                    Text {
                                        id: bytesText
                                        text: bytesPane.visible ? root.controller.bytes : ""
                                        color: Theme.textPrimary
                                        textFormat: Text.AnsiText
                                    }
                                }

                                MouseArea {
                                    id: bytesMouseArea

                                    function handlePointer(px: int, py: int): void {
                                        bytes.focus = true;
                                        const offset = bytes.byteOffsetFromPos(px, py);
                                        if (offset >= 0) {
                                            bytes.activateByte(offset);
                                        }
                                    }

                                    anchors.fill: bytes

                                    onPressed: event => {
                                        handlePointer(event.x, event.y);
                                        event.accepted = true;
                                    }
                                    onMouseXChanged: {
                                        if (pressed) {
                                            handlePointer(mouseX, mouseY);
                                        }
                                    }
                                    onMouseYChanged: {
                                        if (pressed) {
                                            handlePointer(mouseX, mouseY);
                                        }
                                    }
                                    onWheel: event => {
                                        if (event.wheelDeltaY > 0 || event.nativeButton === 64) {
                                            bytes.contentY = Math.max(0, bytes.contentY - 1);
                                            event.accepted = true;
                                        } else if (event.wheelDeltaY < 0 || event.nativeButton === 65) {
                                            const maxScroll = Math.max(0, Math.ceil(root.controller.byteCount / 16) - bytes.height);
                                            bytes.contentY = Math.min(maxScroll, bytes.contentY + 1);
                                            event.accepted = true;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // 4. Autocomplete Suggestions Overlay (kept outside ColumnLayout)
        FilterSuggestionsPopup {
            id: filterSuggestions
            objectName: "filterSuggestions"
            filterActive: filterBar.isFilterActive
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                topMargin: headerBar.height + filterBar.height
            }
            height: Math.min(Math.max(3, cockpit.height - headerBar.height - filterBar.height - 2), Math.min(9, Math.max(3, (suggestions ? suggestions.length : 0) + 2)))
            onSuggestionAccepted: (text, tStart, tLen) => {
                filterBar.applySuggestion(text, tStart, tLen);
            }
        }
    }

    // 5. Bottom Shortcut Bar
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
        isSettingsActive: settingsPopup.visible
        isFollowStreamActive: root.followStreamOpen
        isResizeModeActive: workspace.resizeMode
        isZoomed: workspace.zoomedPane !== null
        followStreamHasMultiSelection: followStreamPopup.hasMultiSelection
        followStreamMultiCount: followStreamPopup.selectionCount
        followStreamNativeMouse: followStreamPopup.nativeMouseMode
        following: root.following

        onFollowToggled: root.toggleFollowing()
        onFollowStreamClicked: root.followStream()
        onFollowStreamDialogClicked: root.openFollowStream()
        onFilterClicked: root.focusPane(filterBar.filterInputItem)
        onFilterApplyClicked: {
            filterBar.applyCurrentFilter();
        }
        onFilterCancelClicked: {
            filterBar.closeFilter();
            root.focusFirstVisiblePane();
        }
        onPickerStartClicked: interfacePicker.selectCurrent()
        onPickerCancelClicked: {
            root.controller.interfacePickerOpen = false;
        }
        onCopyClicked: root.copyContextual()
        onZoomClicked: workspace.toggleZoom()
        onResizeDoneClicked: workspace.resizeMode = false
        onBalanceClicked: {
            workspace.balanceSplits();
            root.persistCustomLayout();
        }
        onFollowStreamCopyClicked: {
            if (followStreamPopup.hasMultiSelection) {
                followStreamPopup.copySelection();
            } else {
                followStreamPopup.copyStream();
            }
        }
        onFollowStreamCopyLineClicked: followStreamPopup.copyCurrentLine()
        onFollowStreamToggleMouseClicked: followStreamPopup.toggleMouseMode()
        onFollowStreamNextClicked: followStreamPopup.nextStream()
        onFollowStreamCaptureClicked: followStreamPopup.toggleCapture()
        onFollowStreamCloseClicked: {
            if (followStreamPopup.hasMultiSelection) {
                followStreamPopup.clearMultiSelection();
            } else {
                followStreamPopup.closeStream();
            }
        }
        onSettingsClicked: settingsPopup.openPopup()
        onSettingsCloseClicked: settingsPopup.close()
    }

    // 6. Interface Picker Modal Overlay
    InterfacePicker {
        id: interfacePicker
        controller: root.controller
        onClosed: {
            root.controller.interfacePickerOpen = false;
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    // 7. Settings Modal Overlay
    SettingsPopup {
        id: settingsPopup
        controller: root.controller
        onLayoutPresetSelected: preset => {
            root.applyLayoutPreset(preset);
        }
        onClosed: {
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    // 8. Follow Stream Modal Overlay
    FollowStreamPopup {
        id: followStreamPopup
        anchors.fill: parent
        anchors.bottomMargin: 1
        visible: root.fits && root.followStreamOpen
        controller: root.controller
        onClosed: {
            root.followStreamOpen = false;
        }
        onFilterApplied: flt => {
            root.controller.applyFilter(flt);
        }
    }

    // 9. Copy Toast Notification Overlay
    Rectangle {
        id: copyToast

        property string toastText: ""

        function show(msg: string): void {
            toastText = msg;
            toastTimer.restart();
        }

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2
        width: Math.min(root.width - 4, toastRow.implicitWidth + 4)
        height: 3
        visible: toastTimer.running && !settingsPopup.visible && !root.controller.interfacePickerOpen
        z: 999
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
    }

    Connections {
        target: root.controller
        function onInterfacePickerOpenChanged(): void {
            if (root.controller.interfacePickerOpen) {
                interfacePicker.openPicker();
            } else {
                interfacePicker.close();
                Qt.callLater(root.ensurePaneFocus);
            }
        }
    }

    Connections {
        target: Clipboard
        function onCopyRequested(text: string): void {
            if (!text || text.length === 0) {
                return;
            }
            let preview = text.trim();
            if (preview.indexOf("\n") !== -1) {
                const lineCount = text.split("\n").length;
                copyToast.show(qsTr("Copied to clipboard (%1 lines)").arg(lineCount));
            } else {
                if (preview.length > 25) {
                    preview = preview.substring(0, 22) + "...";
                }
                copyToast.show(preview.length > 0 ? qsTr("Copied to clipboard: %1").arg(preview) : qsTr("Copied to clipboard"));
            }
        }
    }
}
