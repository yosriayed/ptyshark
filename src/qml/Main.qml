// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Terminal {
    id: root

    required property AppContext app
    readonly property CaptureSession session: root.app.activeSession
    readonly property SettingsStore settings: root.app.settings
    readonly property TrafficTelemetry telemetry: root.session.telemetry
    readonly property PacketBytesController packetBytes: root.session.packetBytes
    readonly property InterfaceListModel interfaces: root.app.interfaces
    readonly property FilterSuggestionModel suggestionModel: root.session.filterSuggestions
    readonly property FollowStreamModel followModel: root.session.followStream
    readonly property LiveCaptureController liveCapture: root.session.liveCapture
    readonly property FileBrowserModel fileBrowser: root.app.fileBrowser
    readonly property PacketSearchController search: root.session.search
    readonly property RunSessionController runSession: root.session.runSession

    readonly property bool fits: width >= LayoutMetrics.minTerminalWidth && height >= LayoutMetrics.minTerminalHeight
    readonly property bool anyModalOpen: root.activeModalCount > 0
    readonly property bool anyTextBarActive: filterBar.isFilterActive || findBar.isInputActive || gotoBar.isInputActive
    readonly property bool ptyInputCaptured: workspaceDock.ptyFocused && workspaceDock.ptyRunning

    property bool terminalColorsQueried: false

    function ensureTerminalColorsQueried(): void {
        if (!root.terminalColorsQueried && root.settings.theme === Ptyshark.ThemeId.Terminal) {
            root.terminalColorsQueried = true;
            root.queryColors();
        }
    }

    function closeInlineBars(): void {
        if (findBar.isOpen) {
            findBar.closeFind();
        }
        if (gotoBar.isOpen) {
            gotoBar.closeGoTo();
        }
    }

    function copyContextual(): void {
        const text = workspaceDock.copyContextualText();
        if (text && text.length > 0) {
            Clipboard.copy(text);
        } else {
            root.session.report(qsTr("Nothing selected to copy"));
        }
    }

    function focusFirstVisiblePane(): void {
        if (root.anyModalOpen) {
            return;
        }
        if (filterBar.isFilterActive) {
            filterBar.closeFilter();
        }
        workspaceDock.focusFirstVisiblePane();
    }

    function ensurePaneFocus(): void {
        if (root.anyModalOpen || root.anyTextBarActive) {
            return;
        }
        workspaceDock.ensurePaneFocus();
    }

    function executeCommand(actionId: string): bool {
        switch (actionId) {
        case "cancelOperation":
            root.session.cancelOperation();
            return true;
        case "filterApply":
            filterBar.applyCurrentFilter();
            return true;
        case "filterComplete":
            filterBar.acceptCurrentSuggestion();
            return true;
        case "filterCancel":
            filterBar.closeFilter();
            root.focusFirstVisiblePane();
            return true;
        case "findNext":
            findBar.triggerFind(true);
            return true;
        case "findPrev":
            findBar.triggerFind(false);
            return true;
        case "findMode":
            root.search.nextMode();
            return true;
        case "findClose":
            findBar.closeFind();
            return true;
        case "findRepeatNext":
            root.search.findNext();
            return true;
        case "findRepeatPrev":
            root.search.findPrevious();
            return true;
        case "gotoSubmit":
            gotoBar.submitGoTo();
            return true;
        case "gotoCancel":
            gotoBar.closeGoTo();
            return true;
        case "balance":
            workspaceDock.balanceSplits();
            return true;
        case "resizeDone":
            workspaceDock.endResizeMode();
            return true;
        case "resetLayout":
            workspaceDock.applyLayoutPreset(root.settings.defaultLayoutPreset);
            root.session.report(qsTr("Layout reset to Auto (default)"));
            return true;
        case "openFile":
            root.closeInlineBars();
            overlays.requestGuardedAction("open", qsTr("opening another capture"));
            return true;
        case "saveFile":
            root.closeInlineBars();
            overlays.openSaveDialog();
            return true;
        case "copy":
            root.copyContextual();
            return true;
        case "fieldActions":
            workspaceDock.triggerCurrentFieldAction();
            return true;
        case "nextBuffer":
            root.packetBytes.nextDataSource();
            return true;
        case "find":
            if (gotoBar.isOpen) {
                gotoBar.closeGoTo();
            }
            if (filterBar.isFilterActive) {
                filterBar.closeFilter();
            }
            findBar.openFind();
            return true;
        case "toggleFind":
            if (gotoBar.isOpen) {
                gotoBar.closeGoTo();
            }
            if (findBar.isOpen && findBar.isInputActive) {
                findBar.closeFind();
            } else {
                findBar.openFind();
            }
            return true;
        case "goto":
            if (findBar.isOpen) {
                findBar.closeFind();
            }
            if (filterBar.isFilterActive) {
                filterBar.closeFilter();
            }
            gotoBar.openGoTo();
            return true;
        case "filter":
            root.closeInlineBars();
            filterBar.openFilter();
            return true;
        case "followStream":
            root.session.followCurrentStream();
            return true;
        case "followDialog":
            overlays.openFollowStream();
            return true;
        case "followToggle":
            workspaceDock.toggleFollowing();
            return true;
        case "jumpToNewest":
            workspaceDock.jumpToNewest();
            return true;
        case "captureToggle":
            if (root.liveCapture.capturing) {
                root.liveCapture.stopCapture();
            } else if (!root.liveCapture.stopping) {
                if (root.liveCapture.captureStopped && root.liveCapture.captureInterface.length > 0) {
                    if (root.session.hasUnsavedData) {
                        overlays.closeFollowStream();
                    }
                    overlays.requestGuardedAction("restartCapture", qsTr("restarting capture"));
                } else {
                    overlays.requestGuardedAction("picker", qsTr("starting a new capture"));
                }
            }
            return true;
        case "openPicker":
            overlays.requestGuardedAction("picker", qsTr("switching capture interface"));
            return true;
        case "clearFilter":
            root.session.clearFilter();
            return true;
        case "markPacket":
            root.session.toggleMarkSelected();
            return true;
        case "ignorePacket":
            root.session.toggleIgnoreSelected();
            return true;
        case "cycleSort":
            root.session.cycleSortColumn();
            return true;
        case "toggleSortOrder":
            root.session.toggleSortOrder();
            return true;
        case "resetSort":
            root.session.resetSort();
            return true;
        case "togglePane1":
            workspaceDock.togglePane(1);
            return true;
        case "togglePane2":
            workspaceDock.togglePane(2);
            return true;
        case "togglePane3":
            workspaceDock.togglePane(3);
            return true;
        case "togglePane4":
            workspaceDock.togglePane(4);
            return true;
        case "rerunCommand":
            if (root.runSession.canRerun) {
                overlays.requestGuardedAction("rerun", qsTr("re-running command"));
            }
            return true;
        case "toggleProcessFilter":
            if (root.runSession.active) {
                root.runSession.toggleProcessFilter();
            }
            return true;
        case "unfocusProcess":
            workspaceDock.focusPacketsPane();
            return true;
        case "focusNextPane":
            if (!root.anyModalOpen) {
                workspaceDock.cycleFocus(false);
            }
            return true;
        case "focusPrevPane":
            if (!root.anyModalOpen) {
                workspaceDock.cycleFocus(true);
            }
            return true;
        case "zoom":
            workspaceDock.toggleZoom();
            return true;
        case "settings":
            overlays.openSettings();
            return true;
        case "help":
            overlays.openHelp();
            return true;
        case "quit":
            overlays.requestGuardedAction("quit", qsTr("quitting"));
            return true;
        case "escape":
            if (filterBar.isFilterActive) {
                filterBar.closeFilter();
                root.focusFirstVisiblePane();
                return true;
            }
            if (gotoBar.isOpen) {
                gotoBar.closeGoTo();
                return true;
            }
            if (findBar.isOpen) {
                findBar.closeFind();
                return true;
            }
            if (workspaceDock.isZoomed) {
                workspaceDock.toggleZoom();
                return true;
            }
            if (root.session.filter.length > 0) {
                root.session.clearFilter();
                return true;
            }
            return false;
        default:
            return false;
        }
    }

    function resolveKeyCommand(event: KeyEvent): string {
        const alt = (event.modifiers & Qt.AltModifier) !== 0;
        const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
        const shift = (event.modifiers & Qt.ShiftModifier) !== 0;
        const textActive = root.anyTextBarActive;

        if (event.key === Qt.Key_0 && alt && !ctrl && !textActive) {
            return "resetLayout";
        }
        if (event.key === Qt.Key_4 && alt && !ctrl && !textActive && workspaceDock.hasProcessPane) {
            return "togglePane4";
        }
        if (alt) {
            return "";
        }
        if ((event.key === Qt.Key_Backtab || (shift && event.key === Qt.Key_Tab) || (event.key === Qt.Key_Backslash && ctrl)) && workspaceDock.ptyFocused) {
            return "unfocusProcess";
        }
        if (root.ptyInputCaptured) {
            return "";
        }
        if (event.key === Qt.Key_F && ctrl && !filterBar.isFilterActive) {
            return "toggleFind";
        }
        if (event.key === Qt.Key_Escape) {
            return "escape";
        }
        if (textActive) {
            return "";
        }
        if (event.key === Qt.Key_4 && !ctrl && workspaceDock.hasProcessPane) {
            return "togglePane4";
        }
        if (event.key === Qt.Key_R && !ctrl && root.runSession.canRerun) {
            return "rerunCommand";
        }
        if (event.key === Qt.Key_P && !ctrl && root.runSession.active && root.runSession.childPid > 0) {
            return "toggleProcessFilter";
        }
        if (event.key === Qt.Key_O && ctrl) {
            return "openFile";
        }
        if ((event.key === Qt.Key_S && ctrl) || (event.key === Qt.Key_W && !ctrl)) {
            return "saveFile";
        }
        if ((event.key === Qt.Key_G && ctrl) || (event.key === Qt.Key_Colon && !ctrl)) {
            return "goto";
        }
        if (event.key === Qt.Key_Question && !ctrl) {
            return "help";
        }
        if (event.key === Qt.Key_M && !ctrl) {
            return "markPacket";
        }
        if ((event.key === Qt.Key_D && ctrl) || (event.key === Qt.Key_X && !ctrl)) {
            return "ignorePacket";
        }
        if (event.key === Qt.Key_Greater && !ctrl) {
            return "cycleSort";
        }
        if (event.key === Qt.Key_Less && !ctrl) {
            return "toggleSortOrder";
        }
        if (event.key === Qt.Key_Equal && !ctrl) {
            return "resetSort";
        }
        if (event.key === Qt.Key_N && !ctrl && root.search.hasLastSearch) {
            return (shift || event.text === "N") ? "findRepeatPrev" : "findRepeatNext";
        }
        if (event.key === Qt.Key_1 && !ctrl) {
            return "togglePane1";
        }
        if (event.key === Qt.Key_2 && !ctrl) {
            return "togglePane2";
        }
        if (event.key === Qt.Key_3 && !ctrl) {
            return "togglePane3";
        }
        if (event.key === Qt.Key_Z && !ctrl) {
            return "zoom";
        }
        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
            return (event.key === Qt.Key_Backtab || shift) ? "focusPrevPane" : "focusNextPane";
        }
        if (event.key === Qt.Key_Slash && !ctrl) {
            return "filter";
        }
        if (event.key === Qt.Key_Y || (event.key === Qt.Key_C && ctrl)) {
            return "copy";
        }
        if ((event.key === Qt.Key_S && !ctrl) || (event.key === Qt.Key_E && ctrl)) {
            return "captureToggle";
        }
        if (event.key === Qt.Key_I && !ctrl) {
            return "openPicker";
        }
        if (event.key === Qt.Key_F && !ctrl) {
            return "followToggle";
        }
        if (event.key === Qt.Key_G && !ctrl) {
            return "jumpToNewest";
        }
        if (event.key === Qt.Key_Right && shift) {
            return "followDialog";
        }
        if (event.key === Qt.Key_Right) {
            return "followStream";
        }
        if ((event.key === Qt.Key_O || event.key === Qt.Key_F2) && !ctrl) {
            return "settings";
        }
        if (event.key === Qt.Key_C && !ctrl) {
            return "clearFilter";
        }
        if (event.key === Qt.Key_Q && !ctrl) {
            return "quit";
        }
        return "";
    }

    color: Theme.bg
    mouseReporting: !root.app.noMouse && !overlays.followNativeMouseMode

    Component.onCompleted: {
        workspaceDock.restoreSavedLayout();
        if (root.runSession.usesEmbeddedPane) {
            workspaceDock.ensureProcessPaneDocked();
        }
        Qt.callLater(() => {
            workspaceDock.workspaceReady = true;
            root.ensureTerminalColorsQueried();
            overlays.syncViewportGuard();
            overlays.openInitialPickerIfRequested();
            if (root.runSession.usesEmbeddedPane) {
                root.runSession.beginRun();
            }
            if (root.fits && !root.anyModalOpen) {
                root.ensurePaneFocus();
            }
        });
    }

    Component.onDestruction: {
        workspaceDock.saveCustomLayoutOnExit();
        root.settings.flush();
    }

    Keys.priority: Keys.BeforeItem
    Keys.onPressed: event => {
        if (root.session.progressActive) {
            if (event.key === Qt.Key_Escape && root.session.progressCancellable) {
                root.executeCommand("cancelOperation");
            }
            event.accepted = true;
            return;
        }
        if (!root.fits || workspaceDock.resizeMode) {
            event.accepted = true;
            return;
        }
        const cmd = root.resolveKeyCommand(event);
        if (cmd.length > 0 && root.executeCommand(cmd)) {
            event.accepted = true;
        }
    }

    Binding {
        target: Theme
        property: "defaultTheme"
        value: root.settings.defaultTheme
    }

    Binding {
        target: Theme
        property: "currentTheme"
        value: root.settings.theme
    }

    Binding {
        target: Theme
        property: "monoMode"
        value: root.capabilities.colorDepth === "mono"
    }

    Binding {
        target: Theme
        property: "terminalSelectedFg"
        value: root.settings.resolveTerminalSelectedFg(root.capabilities)
    }

    OverlayCoordinator {
        id: overlays
        z: -1
        anchors.fill: parent
        app: root.app
        session: root.session
        settings: root.settings
        interfaces: root.interfaces
        liveCapture: root.liveCapture
        followModel: root.followModel
        fileBrowser: root.fileBrowser
        search: root.search
        runSession: root.runSession
        fits: root.fits
        anyModalOpen: root.anyModalOpen

        onRestoreFocusRequested: root.ensurePaneFocus()
        onLayoutPresetSelected: preset => workspaceDock.applyLayoutPreset(preset)
        onPrepareFilterRequested: expression => {
            root.closeInlineBars();
            filterBar.openFilterWithText(expression);
        }
        onCaptureToggleRequested: root.executeCommand("captureToggle")
    }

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

        ColumnLayout {
            id: mainPanes
            anchors.fill: parent
            spacing: 0

            HeaderBar {
                id: headerBar
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                session: root.session
                liveCapture: root.liveCapture
                telemetry: root.telemetry
                packetBytes: root.packetBytes
                runSession: root.runSession
            }

            FilterBar {
                id: filterBar
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                suggestionModel: root.suggestionModel
                appliedFilter: root.session.filter
                filterHistory: root.settings.filterHistory
                suggestionsVisible: filterSuggestions.visible
                suggestionsPopupOpen: filterSuggestions.popupOpen
                suggestionsUserNavigated: filterSuggestions.userNavigated

                onIsFilterActiveChanged: {
                    if (filterBar.isFilterActive) {
                        root.closeInlineBars();
                    }
                }
                onFilterAccepted: filterText => {
                    if (root.session.applyFilter(filterText)) {
                        filterBar.closeFilter();
                        root.focusFirstVisiblePane();
                    }
                }
                onFilterCancelled: {
                    root.focusFirstVisiblePane();
                }
                onSuggestionsSyncRequested: forceOpen => filterSuggestions.syncAfterModelUpdate(forceOpen)
                onSuggestionsDismissRequested: filterSuggestions.dismiss()
                onSuggestionsAcceptRequested: filterSuggestions.acceptCurrent()
                onSuggestionsNextRequested: filterSuggestions.selectNext()
                onSuggestionsPreviousRequested: filterSuggestions.selectPrevious()
            }

            FindBar {
                id: findBar
                objectName: "findBar"
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? 1 : 0
                search: root.search
                onClosed: Qt.callLater(root.ensurePaneFocus)
            }

            GoToBar {
                id: gotoBar
                objectName: "gotoBar"
                Layout.fillWidth: true
                Layout.preferredHeight: visible ? 1 : 0
                search: root.search
                totalCount: root.session.totalCount
                onClosed: Qt.callLater(root.ensurePaneFocus)
            }

            HorizontalRule {
                id: topRule
                visible: !Theme.hasSurfaceChrome
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.preferredHeight: visible ? 1 : 0
                blank: filterSuggestions.visible
                color: {
                    if (findBar.visible) {
                        return findBar.accentColor;
                    }
                    if (gotoBar.visible) {
                        return Theme.borderFocus;
                    }
                    return filterBar.accentColor;
                }
            }

            WorkspaceDock {
                id: workspaceDock
                Layout.fillWidth: true
                Layout.fillHeight: true
                session: root.session
                settings: root.settings
                liveCapture: root.liveCapture
                packetBytes: root.packetBytes
                runSession: root.runSession
                ansiPalette: root.capabilities.ansiPalette
                noMouse: root.app.noMouse
                wideLayout: cockpit.wideLayout
                shortcutsEnabled: root.fits && !root.anyTextBarActive && !root.anyModalOpen && !root.session.progressActive
                onFollowStreamDialogRequested: overlays.openFollowStream()
                onFieldActionRequested: (label, filterExpr, value) => {
                    overlays.openFieldAction(label, filterExpr, value);
                }
                onRerunRequested: root.executeCommand("rerunCommand")
            }

            StatusBar {
                id: statusBar
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                leftText: {
                    if (root.session.status.length > 0) {
                        return root.session.status;
                    }
                    const stream = root.session.selectedStream;
                    let text = qsTr("▲▼ Select");
                    if (stream.length > 0) {
                        text += qsTr("  ► %1  ⇧► Follow").arg(stream);
                    }
                    if (root.session.filter.length > 0) {
                        text += qsTr("  ◄ Clear");
                    } else if (root.app.logPath.length > 0) {
                        text += qsTr("  Log: %1").arg(root.app.logPath);
                    }
                    return text;
                }
                leftColor: root.session.progressActive ? Theme.accentAmber : Theme.textDim
                rightText: {
                    if (root.session.progressActive) {
                        return root.session.progressCancellable ? qsTr("[%1: %2% · Esc Cancel]").arg(root.session.progressTask).arg(root.session.progressPercent) : qsTr("[%1: %2%]").arg(root.session.progressTask).arg(root.session.progressPercent);
                    }
                    if (workspaceDock.resizeMode) {
                        return qsTr("[RESIZE: Arrows/HJKL · Enter/Esc Done]");
                    }
                    if (workspaceDock.isZoomed) {
                        return qsTr("[ZOOM: %1 · Z/Esc]").arg(workspaceDock.zoomedTitle);
                    }
                    if (root.session.visibleCount > 0) {
                        return qsTr("%1/%2 pkts").arg(root.session.selectedRow >= 0 ? (root.session.selectedRow + 1) : 0).arg(root.session.visibleCount);
                    }
                    return "";
                }
                rightColor: (root.session.progressActive || workspaceDock.resizeMode) ? Theme.accentAmber : (workspaceDock.isZoomed ? Theme.accentCyan : Theme.hiFg)
                rightBold: root.session.progressActive || workspaceDock.resizeMode || workspaceDock.isZoomed
                modalActive: root.anyModalOpen
            }
        }

        DimScrim {
            id: filterBackdrop
            objectName: "filterBackdrop"
            visible: filterSuggestions.visible && !root.anyModalOpen
            z: 9
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                bottom: parent.bottom
                topMargin: headerBar.height + filterBar.height
            }

            MouseArea {
                anchors.fill: parent
                onClicked: {
                    filterSuggestions.dismiss();
                    filterBar.focusFilterInput();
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
                leftMargin: 1
                rightMargin: 1
                topMargin: headerBar.height + filterBar.height
            }
            height: Math.min(Math.max(3, cockpit.height - headerBar.height - filterBar.height - 2), Math.min(9, Math.max(3, root.suggestionModel.count + 2)))
            onSuggestionAccepted: (text, tStart, tLen) => {
                filterBar.applySuggestion(text, tStart, tLen);
            }
            onRefocusRequested: {
                filterBar.focusFilterInput();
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
        runSession: root.runSession
        activePaneId: workspaceDock.focusedPaneId
        dataSourceCount: root.packetBytes.dataSourceCount
        selectedStream: root.session.selectedStream
        hasFilter: root.session.filter.length > 0
        isProgressActive: root.session.progressActive
        isProgressCancellable: root.session.progressCancellable
        isFilterActive: filterBar.isFilterActive
        isFindActive: findBar.isInputActive
        isGoToActive: gotoBar.isInputActive
        isResizeModeActive: workspaceDock.resizeMode
        isPtyInputCaptured: root.ptyInputCaptured
        isZoomed: workspaceDock.isZoomed
        following: workspaceDock.following
        modalActive: root.anyModalOpen

        onActionTriggered: actionId => root.executeCommand(actionId)
    }

    MouseArea {
        anchors.fill: parent
        z: 999
        visible: root.session.progressActive || root.session.busy
        acceptedButtons: Qt.AllButtons
        onPressed: event => {
            event.accepted = true;
        }
        onWheel: event => {
            event.accepted = true;
        }
    }

    Connections {
        target: root.settings
        function onThemeChanged(): void {
            Qt.callLater(root.ensureTerminalColorsQueried);
        }
    }

    Connections {
        target: root.session
        function onMatchedFieldRequested(idx: var): void {
            workspaceDock.revealMatchedField(idx);
        }
    }
}
