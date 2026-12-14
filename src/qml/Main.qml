// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import QmlTui.Dock
import WiresharkTerminal

Terminal {
    id: root

    required property CaptureController controller
    readonly property SettingsStore settings: root.controller.settings
    readonly property TrafficTelemetry telemetry: root.controller.telemetry
    readonly property PacketBytesController packetBytes: root.controller.packetBytes
    readonly property InterfaceListModel interfaces: root.controller.interfaces
    readonly property FilterSuggestionModel suggestionModel: root.controller.filterSuggestions
    readonly property FollowStreamModel followModel: root.controller.followStream
    readonly property LiveCaptureController liveCapture: root.controller.liveCapture
    readonly property FileBrowserModel fileBrowser: root.controller.fileBrowser
    readonly property PacketSearchController search: root.controller.search

    readonly property bool fits: width >= LayoutMetrics.minTerminalWidth && height >= LayoutMetrics.minTerminalHeight

    property bool workspaceReady: false
    property bool applyingLayout: false
    property string pendingGuardedAction: ""
    property string pendingGuardedLabel: ""

    function activePaneItem(): Item {
        if (packetsPaneContent.activeFocus) {
            return packetsPaneContent;
        }
        if (detailsPaneContent.treeItem.activeFocus) {
            return detailsPaneContent.treeItem;
        }
        if (bytesPaneContent.scrollItem.activeFocus) {
            return bytesPaneContent.scrollItem;
        }
        return null;
    }

    function activePaneId(): string {
        if (packetsPaneContent.activeFocus) {
            return "packets";
        }
        if (detailsPaneContent.treeItem.activeFocus) {
            return "details";
        }
        if (bytesPaneContent.scrollItem.activeFocus) {
            return "bytes";
        }
        return workspace.activePane ? workspace.activePane.paneId : "";
    }

    function anyModalOpen(): bool {
        return root.interfaces.pickerOpen || settingsPopup.visible || followStreamPopup.visible || fileDialogPopup.visible || unsavedCapturePopup.visible || fieldActionPopup.visible || helpPopup.visible;
    }

    function anyTextBarActive(): bool {
        return filterBar.isFilterActive || findBar.isInputActive || gotoBar.isInputActive;
    }

    function closeInlineBars(): void {
        if (findBar.isOpen) {
            findBar.closeFind();
        }
        if (gotoBar.isOpen) {
            gotoBar.closeGoTo();
        }
    }

    function executeGuardedActionNow(actionId: string): void {
        if (actionId === "quit") {
            Qt.quit();
        } else if (actionId === "open") {
            fileDialogPopup.openForLoad();
        } else if (actionId === "picker") {
            root.interfaces.pickerOpen = true;
        } else if (actionId === "restartCapture") {
            root.liveCapture.restartCapture();
        }
    }

    function requestGuardedAction(actionId: string, label: string): void {
        if (!root.controller.hasUnsavedData) {
            executeGuardedActionNow(actionId);
            return;
        }
        root.pendingGuardedAction = actionId;
        root.pendingGuardedLabel = label;
        if (root.liveCapture.capturing) {
            root.liveCapture.stopForGuardedAction(actionId);
            return;
        }
        unsavedCapturePopup.openPrompt(root.controller.totalCount, label);
    }

    function openSaveDialog(): void {
        if (root.liveCapture.capturing) {
            root.controller.report(qsTr("Stop live capture before saving"));
            return;
        }
        if (root.controller.totalCount <= 0) {
            root.controller.report(qsTr("No capture packets to save"));
            return;
        }
        fileDialogPopup.openForSave();
    }

    function copyContextual(): void {
        let text = "";
        if (packetsPaneContent.activeFocus) {
            text = root.controller.selectedPacketSummary();
        } else if (detailsPaneContent.treeItem.activeFocus) {
            text = detailsPaneContent.currentItemText();
        } else if (bytesPaneContent.scrollItem.activeFocus) {
            text = root.packetBytes.selectedBytesHex();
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
        if (workspace.resizeMode || anyTextBarActive()) {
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
            workspace.focusPane(paneId);
        } else {
            workspace.setPaneCollapsed(paneId, true);
        }
        root.applyingLayout = false;
    }

    function applyLayoutPreset(preset: int): void {
        const curActive = activePaneId();
        const hadFocus = activePaneItem() !== null;
        root.applyingLayout = true;
        const json = LayoutMetrics.buildPresetLayoutJson(preset, cockpit.wideLayout, [], curActive);
        workspace.restoreLayout(json);
        root.applyingLayout = false;
        if (preset === Wstui.LayoutPreset.Auto) {
            root.settings.resetLayout();
        } else {
            root.settings.layoutPreset = preset;
            root.settings.layout = workspace.saveLayout();
        }
        if (hadFocus) {
            workspace.focusPane(curActive && curActive.length > 0 ? curActive : "packets");
        }
    }

    function persistCustomLayout(): void {
        if (!root.workspaceReady || root.applyingLayout) {
            return;
        }
        root.settings.layoutPreset = Wstui.LayoutPreset.Custom;
        root.settings.layout = workspace.saveLayout();
    }

    function openFollowStream(): void {
        if (root.controller.selectedRow >= 0) {
            followStreamPopup.openForCurrentPacket();
        }
    }

    function dispatchBottomBarAction(actionId: string): void {
        switch (actionId) {
        case "filterApply":
            filterBar.applyCurrentFilter();
            break;
        case "filterComplete":
            filterBar.acceptCurrentSuggestion();
            break;
        case "filterCancel":
            filterBar.closeFilter();
            root.focusFirstVisiblePane();
            break;
        case "findNext":
            findBar.triggerFind(true);
            break;
        case "findPrev":
            findBar.triggerFind(false);
            break;
        case "findMode":
            root.search.nextMode();
            break;
        case "findClose":
            findBar.closeFind();
            break;
        case "gotoSubmit":
            gotoBar.submitGoTo();
            break;
        case "gotoCancel":
            gotoBar.closeGoTo();
            break;
        case "balance":
            workspace.balanceSplits();
            root.persistCustomLayout();
            break;
        case "resizeDone":
            workspace.resizeMode = false;
            break;
        case "copy":
            root.copyContextual();
            break;
        case "filter":
            root.closeInlineBars();
            filterBar.openFilter();
            break;
        case "followStream":
            root.controller.followCurrentStream();
            break;
        case "followDialog":
            root.openFollowStream();
            break;
        case "followToggle":
            packetsPaneContent.toggleFollowing();
            break;
        case "captureToggle":
            if (root.liveCapture.capturing) {
                root.liveCapture.stopCapture();
            } else if (root.liveCapture.captureStopped && root.liveCapture.captureInterface.length > 0) {
                root.requestGuardedAction("restartCapture", qsTr("restarting capture"));
            } else {
                root.requestGuardedAction("picker", qsTr("starting a new capture"));
            }
            break;
        case "openPicker":
            root.requestGuardedAction("picker", qsTr("switching capture interface"));
            break;
        case "clearFilter":
            root.controller.clearFilter();
            break;
        case "zoom":
            workspace.toggleZoom();
            break;
        case "settings":
            settingsPopup.openPopup();
            break;
        case "help":
            helpPopup.openHelp();
            break;
        case "quit":
            root.requestGuardedAction("quit", qsTr("quitting"));
            break;
        default:
            break;
        }
    }

    color: Theme.bg
    mouseReporting: !root.controller.noMouse && (!followStreamPopup.visible || !followStreamPopup.nativeMouseMode)

    Component.onCompleted: {
        if (root.settings.layout.length > 0) {
            root.applyingLayout = true;
            if (!workspace.restoreLayout(root.settings.layout)) {
                root.settings.resetLayout();
            }
            root.applyingLayout = false;
        }
        Qt.callLater(() => {
            root.workspaceReady = true;
            if (root.interfaces.pickerOpen) {
                interfacePicker.openPicker();
            } else {
                root.ensurePaneFocus();
            }
        });
    }

    Component.onDestruction: {
        if (root.workspaceReady && root.settings.layoutPreset === Wstui.LayoutPreset.Custom) {
            root.settings.layout = workspace.saveLayout();
        }
        root.settings.flush();
    }

    Keys.priority: Keys.BeforeItem
    Keys.onPressed: event => {
        if (!root.fits && event.key === Qt.Key_Q) {
            Qt.quit();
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
        const textActive = root.anyTextBarActive();

        if (event.key === Qt.Key_0 && alt && !ctrl && !textActive) {
            root.applyLayoutPreset(Wstui.LayoutPreset.Auto);
            root.controller.report(qsTr("Layout reset to Auto (default)"));
        } else if (alt) {
            return;
        } else if (event.key === Qt.Key_O && ctrl && !textActive) {
            root.closeInlineBars();
            root.requestGuardedAction("open", qsTr("opening another capture"));
        } else if (((event.key === Qt.Key_S && ctrl) || (event.key === Qt.Key_W && !ctrl)) && !textActive) {
            root.closeInlineBars();
            root.openSaveDialog();
        } else if (event.key === Qt.Key_F && ctrl && !filterBar.isFilterActive) {
            if (gotoBar.isOpen) {
                gotoBar.closeGoTo();
            }
            if (findBar.isOpen && findBar.isInputActive) {
                findBar.closeFind();
            } else {
                findBar.openFind();
            }
        } else if (((event.key === Qt.Key_G && ctrl) || (event.key === Qt.Key_Colon && !ctrl)) && !textActive) {
            if (findBar.isOpen) {
                findBar.closeFind();
            }
            gotoBar.openGoTo();
        } else if (event.key === Qt.Key_Question && !ctrl && !textActive) {
            helpPopup.openHelp();
        } else if (event.key === Qt.Key_N && !ctrl && !textActive && root.search.hasLastSearch) {
            if (shift || event.text === "N") {
                root.search.findPrevious();
            } else {
                root.search.findNext();
            }
        } else if (event.key === Qt.Key_1 && !ctrl && !textActive) {
            root.togglePane(1);
        } else if (event.key === Qt.Key_2 && !ctrl && !textActive) {
            root.togglePane(2);
        } else if (event.key === Qt.Key_3 && !ctrl && !textActive) {
            root.togglePane(3);
        } else if (event.key === Qt.Key_Z && !ctrl && !textActive) {
            workspace.toggleZoom();
        } else if ((event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) && !textActive) {
            cycleFocus(event.key === Qt.Key_Backtab || shift);
        } else if (event.key === Qt.Key_Slash && !ctrl && !textActive) {
            root.closeInlineBars();
            filterBar.openFilter();
        } else if ((event.key === Qt.Key_Y || (event.key === Qt.Key_C && ctrl)) && !textActive) {
            root.copyContextual();
        } else if (((event.key === Qt.Key_S && !ctrl) || (event.key === Qt.Key_E && ctrl)) && !textActive) {
            if (root.liveCapture.capturing) {
                root.liveCapture.stopCapture();
            } else if (root.liveCapture.captureStopped && root.liveCapture.captureInterface.length > 0) {
                root.requestGuardedAction("restartCapture", qsTr("restarting capture"));
            } else {
                root.requestGuardedAction("picker", qsTr("starting a new capture"));
            }
        } else if (event.key === Qt.Key_I && !ctrl && !textActive) {
            root.requestGuardedAction("picker", qsTr("switching capture interface"));
        } else if (event.key === Qt.Key_F && !ctrl && !textActive) {
            packetsPaneContent.toggleFollowing();
        } else if (event.key === Qt.Key_G && !ctrl && !textActive) {
            packetsPaneContent.jumpToNewest();
        } else if (event.key === Qt.Key_Right && shift && !textActive) {
            root.openFollowStream();
        } else if (event.key === Qt.Key_Right && !textActive) {
            root.controller.followCurrentStream();
        } else if ((event.key === Qt.Key_O || event.key === Qt.Key_F2) && !ctrl && !textActive) {
            settingsPopup.openPopup();
        } else if (event.key === Qt.Key_C && !ctrl && !textActive) {
            root.controller.clearFilter();
        } else if (event.key === Qt.Key_Q && !ctrl && !textActive) {
            root.requestGuardedAction("quit", qsTr("quitting"));
        } else if (event.key === Qt.Key_Escape) {
            if (filterBar.isFilterActive) {
                filterBar.closeFilter();
                root.focusFirstVisiblePane();
            } else if (gotoBar.isOpen) {
                gotoBar.closeGoTo();
            } else if (findBar.isOpen) {
                findBar.closeFind();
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
        value: root.settings.theme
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

        readonly property bool wideLayout: root.width >= LayoutMetrics.wideLayoutWidth

        anchors.fill: parent
        anchors.bottomMargin: 1
        visible: root.fits

        onVisibleChanged: {
            if (visible) {
                root.ensurePaneFocus();
            }
        }

        onWideLayoutChanged: {
            if (root.workspaceReady && root.settings.layoutPreset === Wstui.LayoutPreset.Auto) {
                const curActive = root.activePaneId();
                const hadFocus = root.activePaneItem() !== null;
                root.applyingLayout = true;
                workspace.restoreLayout(LayoutMetrics.buildPresetLayoutJson(Wstui.LayoutPreset.Auto, cockpit.wideLayout, workspace.collapsedPaneIds(), curActive));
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

            HeaderBar {
                id: headerBar
                Layout.fillWidth: true
                Layout.preferredHeight: 3
                controller: root.controller
                liveCapture: root.liveCapture
                telemetry: root.telemetry
                packetBytes: root.packetBytes
                following: packetsPaneContent.following
            }

            FilterBar {
                id: filterBar
                Layout.fillWidth: true
                Layout.preferredHeight: 3
                suggestionModel: root.suggestionModel
                appliedFilter: root.controller.filter
                filterHistory: root.settings.filterHistory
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

            FindBar {
                id: findBar
                objectName: "findBar"
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? 3 : 0
                search: root.search
                onClosed: Qt.callLater(root.ensurePaneFocus)
            }

            GoToBar {
                id: gotoBar
                objectName: "gotoBar"
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? 3 : 0
                search: root.search
                totalCount: root.controller.totalCount
                onClosed: Qt.callLater(root.ensurePaneFocus)
            }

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
                    enabled: root.fits && !root.anyTextBarActive() && !root.anyModalOpen()
                }

                DockSplit {
                    id: rootSplit
                    orientation: Qt.Vertical
                    ratio: 0.48

                    DockPane {
                        id: packetsPane
                        objectName: "packetsPane"
                        paneId: "packets"
                        title: qsTr("1 Packet List")
                        closable: false
                        preferredFocusItem: packetsPaneContent
                        Split.minimumHeight: 4
                        Split.minimumWidth: 24
                        Split.collapsible: true
                        Split.collapsePriority: 0

                        headerTrailing: Row {
                            spacing: 0

                            Text {
                                text: root.liveCapture.capturing ? (packetsPaneContent.following ? qsTr(" [Following] ") : qsTr(" [Scrolled] ")) : qsTr(" [Table] ")
                                textFormat: Text.PlainText
                                color: root.liveCapture.capturing ? (packetsPaneContent.following ? Theme.accentGreen : Theme.accentAmber) : Theme.accentCyan
                            }

                            Text {
                                visible: root.controller.selectedFrame > 0
                                text: qsTr("Frame #%1 ").arg(root.controller.selectedFrame)
                                textFormat: Text.PlainText
                                color: Theme.accentCyan
                            }
                        }

                        PacketListPane {
                            id: packetsPaneContent
                            anchors.fill: parent
                            controller: root.controller
                            liveCapture: root.liveCapture
                            onPacketSelectionChanged: bytesPaneContent.resetScroll()
                            onFollowStreamRequested: root.controller.followCurrentStream()
                            onFollowStreamDialogRequested: root.openFollowStream()
                        }
                    }

                    DockSplit {
                        id: bottomSplit
                        orientation: cockpit.wideLayout ? Qt.Horizontal : Qt.Vertical
                        Split.fillHeight: true
                        Split.minimumHeight: 4

                        DockPane {
                            id: detailsPane
                            objectName: "detailsPane"
                            paneId: "details"
                            title: qsTr("2 Packet Details")
                            closable: false
                            preferredFocusItem: detailsPaneContent.treeItem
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

                            PacketDetailsPane {
                                id: detailsPaneContent
                                anchors.fill: parent
                                controller: root.controller
                                packetBytes: root.packetBytes
                                syncingByte: bytesPaneContent.syncingByte
                                onFieldScrollRequested: line => bytesPaneContent.scrollToLine(line)
                                onFollowStreamDialogRequested: root.openFollowStream()
                                onFieldActionRequested: (label, abbrev, filterExpr, value) => {
                                    fieldActionPopup.openForField(label, abbrev, filterExpr, value, root.controller.filter.length > 0);
                                }
                            }
                        }

                        DockPane {
                            id: bytesPane
                            objectName: "bytesPane"
                            paneId: "bytes"
                            title: qsTr("3 Packet Bytes")
                            closable: false
                            preferredFocusItem: bytesPaneContent.scrollItem
                            Split.preferredWidth: 76
                            Split.minimumWidth: 30
                            Split.minimumHeight: 3
                            Split.collapsible: true
                            Split.collapsePriority: 2

                            headerTrailing: Row {
                                spacing: 0

                                Text {
                                    visible: bytesPane.width >= LayoutMetrics.bytesBadgeWidth
                                    text: qsTr(" [Hex / ASCII] ")
                                    textFormat: Text.PlainText
                                    color: Theme.accentAmber
                                }

                                Text {
                                    readonly property string summary: {
                                        if (root.packetBytes.byteCount <= 0) {
                                            return "";
                                        }
                                        let str = "";
                                        if (root.packetBytes.selectedByte >= 0) {
                                            str += qsTr("Byte #%1").arg(root.packetBytes.selectedByte);
                                        }
                                        if (root.packetBytes.fieldLength > 0 && root.packetBytes.fieldStart >= 0) {
                                            str += (str ? " -> [" : "[") + root.packetBytes.fieldStart + ".." + (root.packetBytes.fieldStart + root.packetBytes.fieldLength - 1) + " (" + root.packetBytes.fieldLength + " B)]";
                                        }
                                        return str ? str : qsTr("%1 B").arg(root.packetBytes.byteCount);
                                    }
                                    visible: summary.length > 0
                                    text: (bytesPane.width >= LayoutMetrics.bytesBadgeWidth ? "" : " ") + summary + " "
                                    textFormat: Text.PlainText
                                    color: root.packetBytes.fieldLength > 0 ? Theme.accentCyan : Theme.accentAmber
                                }
                            }

                            PacketBytesPane {
                                id: bytesPaneContent
                                anchors.fill: parent
                                controller: root.controller
                                packetBytes: root.packetBytes
                                onByteFieldMatched: idx => detailsPaneContent.expandToIndex(idx)
                            }
                        }
                    }
                }
            }
        }

        FilterSuggestionsPopup {
            id: filterSuggestions
            objectName: "filterSuggestions"
            suggestionModel: root.suggestionModel
            filterActive: filterBar.isFilterActive
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                topMargin: headerBar.height + filterBar.height
            }
            height: Math.min(Math.max(3, cockpit.height - headerBar.height - filterBar.height - 2), Math.min(9, Math.max(3, root.suggestionModel.count + 2)))
            onSuggestionAccepted: (text, tStart, tLen) => {
                filterBar.applySuggestion(text, tStart, tLen);
            }
        }
    }

    BottomBar {
        id: bottomBar
        visible: root.fits
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        liveCapture: root.liveCapture
        selectedStream: root.controller.selectedStream
        hasFilter: root.controller.filter.length > 0
        isFilterActive: filterBar.isFilterActive
        isFindActive: findBar.isInputActive
        isGoToActive: gotoBar.isInputActive
        isResizeModeActive: workspace.resizeMode
        isZoomed: workspace.zoomedPane !== null
        following: packetsPaneContent.following
        modalActive: root.anyModalOpen()

        onActionTriggered: actionId => root.dispatchBottomBarAction(actionId)
    }

    InterfacePicker {
        id: interfacePicker
        interfaces: root.interfaces
        liveCapture: root.liveCapture
        onClosed: {
            root.interfaces.pickerOpen = false;
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    SettingsPopup {
        id: settingsPopup
        settings: root.settings
        onLayoutPresetSelected: preset => {
            root.applyLayoutPreset(preset);
        }
        onClosed: {
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    FollowStreamPopup {
        id: followStreamPopup
        followModel: root.followModel
        liveCapture: root.liveCapture
        totalPacketCount: root.controller.totalCount
        onReportMessage: msg => root.controller.report(msg)
        onFilterApplied: flt => {
            root.controller.applyFilter(flt);
        }
        onJumpToPacketRequested: frameNumber => {
            root.search.goToFrame(frameNumber);
        }
        onClosed: {
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    FileDialogPopup {
        id: fileDialogPopup
        objectName: "fileDialogPopup"
        controller: root.controller
        fileBrowser: root.fileBrowser
        settings: root.settings
        onFileOpened: path => {
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
            Qt.callLater(root.ensurePaneFocus);
        }
        onFileSaved: path => {
            const nextAction = root.pendingGuardedAction;
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
            if (nextAction.length > 0) {
                root.executeGuardedActionNow(nextAction);
            } else {
                Qt.callLater(root.ensurePaneFocus);
            }
        }
        onCancelled: {
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    UnsavedCapturePopup {
        id: unsavedCapturePopup
        objectName: "unsavedCapturePopup"
        onSaveChosen: {
            fileDialogPopup.openForSave();
        }
        onDiscardChosen: {
            const nextAction = root.pendingGuardedAction;
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
            root.executeGuardedActionNow(nextAction);
        }
        onCancelChosen: {
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    FieldActionPopup {
        id: fieldActionPopup
        objectName: "fieldActionPopup"
        onApplyFilterRequested: (expr, action) => {
            const composed = root.search.composeFieldFilter(root.controller.filter, expr, action);
            root.controller.applyFilter(composed);
            Qt.callLater(root.ensurePaneFocus);
        }
        onPrepareFilterRequested: (expr, action) => {
            const composed = root.search.composeFieldFilter(root.controller.filter, expr, action);
            root.closeInlineBars();
            filterBar.openFilterWithText(composed);
        }
        onCopyTextRequested: text => {
            if (text.length > 0) {
                Clipboard.copy(text);
            }
            Qt.callLater(root.ensurePaneFocus);
        }
        onClosed: {
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    HelpPopup {
        id: helpPopup
        objectName: "helpPopup"
        onClosed: {
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    CopyToast {
        id: copyToast
        owner: followStreamPopup.visible ? followStreamPopup : (fieldActionPopup.visible ? fieldActionPopup : null)
        suppressed: settingsPopup.visible || root.interfaces.pickerOpen || fileDialogPopup.visible || unsavedCapturePopup.visible || helpPopup.visible
    }

    Connections {
        target: root.controller
        function onMatchedFieldRequested(idx: var): void {
            detailsPaneContent.expandToIndex(idx);
            if (root.packetBytes.fieldStart >= 0 && root.packetBytes.fieldLength > 0) {
                bytesPaneContent.scrollToLine(Math.floor(root.packetBytes.fieldStart / 16));
            }
        }
    }

    Connections {
        target: root.liveCapture
        function onGuardedStopFinished(actionId: string): void {
            if (root.pendingGuardedAction !== actionId) {
                return;
            }
            if (root.controller.hasUnsavedData) {
                unsavedCapturePopup.openPrompt(root.controller.totalCount, root.pendingGuardedLabel);
            } else {
                const act = root.pendingGuardedAction;
                root.pendingGuardedAction = "";
                root.pendingGuardedLabel = "";
                root.executeGuardedActionNow(act);
            }
        }
    }

    Connections {
        target: root.interfaces
        function onPickerOpenChanged(): void {
            if (root.interfaces.pickerOpen) {
                interfacePicker.openPicker();
            } else {
                interfacePicker.close();
                Qt.callLater(root.ensurePaneFocus);
            }
        }
    }
}
