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

    readonly property bool fits: width >= LayoutMetrics.minTerminalWidth && height >= LayoutMetrics.minTerminalHeight

    property string pendingGuardedAction: ""
    property string pendingGuardedLabel: ""
    property bool terminalColorsQueried: false

    function ensureTerminalColorsQueried(): void {
        if (!root.terminalColorsQueried && root.settings.theme === Ptyshark.ThemeId.Terminal) {
            root.terminalColorsQueried = true;
            root.queryColors();
        }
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
        if (!root.session.hasUnsavedData) {
            executeGuardedActionNow(actionId);
            return;
        }
        root.pendingGuardedAction = actionId;
        root.pendingGuardedLabel = label;
        if (root.liveCapture.capturing || root.liveCapture.stopping) {
            root.liveCapture.stopForGuardedAction(actionId);
            return;
        }
        unsavedCapturePopup.openPrompt(root.session.totalCount, label);
    }

    function openSaveDialog(): void {
        if (root.liveCapture.capturing || root.liveCapture.stopping) {
            root.session.report(qsTr("Stop live capture before saving"));
            return;
        }
        if (root.session.totalCount <= 0) {
            root.session.report(qsTr("No capture packets to save"));
            return;
        }
        root.pendingGuardedAction = "";
        root.pendingGuardedLabel = "";
        fileDialogPopup.openForSave();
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
        if (anyModalOpen()) {
            return;
        }
        if (filterBar.isFilterActive) {
            filterBar.closeFilter();
        }
        workspaceDock.focusFirstVisiblePane();
    }

    function ensurePaneFocus(): void {
        if (anyModalOpen() || anyTextBarActive()) {
            return;
        }
        workspaceDock.ensurePaneFocus();
    }

    function openFollowStream(): void {
        if (root.session.selectedRow >= 0) {
            followStreamPopup.openForCurrentPacket();
        }
    }

    function dispatchBottomBarAction(actionId: string): void {
        switch (actionId) {
        case "cancelOperation":
            root.session.cancelOperation();
            break;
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
            workspaceDock.workspace.balanceSplits();
            workspaceDock.persistCustomLayout();
            break;
        case "resizeDone":
            workspaceDock.workspace.resizeMode = false;
            break;
        case "copy":
            root.copyContextual();
            break;
        case "fieldActions":
            workspaceDock.detailsPaneContent.triggerCurrentFieldAction();
            break;
        case "nextBuffer":
            root.packetBytes.nextDataSource();
            break;
        case "find":
            if (gotoBar.isOpen) {
                gotoBar.closeGoTo();
            }
            if (filterBar.isFilterActive) {
                filterBar.closeFilter();
            }
            findBar.openFind();
            break;
        case "goto":
            if (findBar.isOpen) {
                findBar.closeFind();
            }
            if (filterBar.isFilterActive) {
                filterBar.closeFilter();
            }
            gotoBar.openGoTo();
            break;
        case "filter":
            root.closeInlineBars();
            filterBar.openFilter();
            break;
        case "followStream":
            root.session.followCurrentStream();
            break;
        case "followDialog":
            root.openFollowStream();
            break;
        case "followToggle":
            workspaceDock.packetsPaneContent.toggleFollowing();
            break;
        case "captureToggle":
            if (root.liveCapture.capturing) {
                root.liveCapture.stopCapture();
            } else if (root.liveCapture.stopping) {
                break;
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
            root.session.clearFilter();
            break;
        case "zoom":
            workspaceDock.workspace.toggleZoom();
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
    mouseReporting: !root.app.noMouse && (!followStreamPopup.visible || !followStreamPopup.nativeMouseMode)

    Component.onCompleted: {
        workspaceDock.restoreSavedLayout();
        Qt.callLater(() => {
            workspaceDock.workspaceReady = true;
            root.ensureTerminalColorsQueried();
            if (root.interfaces.pickerOpen) {
                interfacePicker.openPicker();
            } else {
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
                root.session.cancelOperation();
            }
            event.accepted = true;
            return;
        }
        if (!root.fits) {
            const noMods = (event.modifiers & (Qt.ControlModifier | Qt.AltModifier)) === 0;
            if (event.key === Qt.Key_Q && noMods) {
                Qt.quit();
            }
            event.accepted = true;
            return;
        }
        if (workspaceDock.resizeMode) {
            event.accepted = true;
            return;
        }
        const alt = (event.modifiers & Qt.AltModifier) !== 0;
        const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
        const shift = (event.modifiers & Qt.ShiftModifier) !== 0;
        const textActive = root.anyTextBarActive();

        if (event.key === Qt.Key_0 && alt && !ctrl && !textActive) {
            workspaceDock.applyLayoutPreset(root.settings.defaultLayoutPreset);
            root.session.report(qsTr("Layout reset to Auto (default)"));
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
        } else if (event.key === Qt.Key_M && !textActive) {
            root.session.toggleMarkSelected();
        } else if (((event.key === Qt.Key_D && ctrl) || (event.key === Qt.Key_X && !ctrl)) && !textActive) {
            root.session.toggleIgnoreSelected();
        } else if (event.key === Qt.Key_Greater && !ctrl && !textActive) {
            root.session.cycleSortColumn();
        } else if (event.key === Qt.Key_Less && !ctrl && !textActive) {
            root.session.toggleSortOrder();
        } else if (event.key === Qt.Key_Equal && !ctrl && !textActive) {
            root.session.resetSort();
        } else if (event.key === Qt.Key_N && !ctrl && !textActive && root.search.hasLastSearch) {
            if (shift || event.text === "N") {
                root.search.findPrevious();
            } else {
                root.search.findNext();
            }
        } else if (event.key === Qt.Key_1 && !ctrl && !textActive) {
            workspaceDock.togglePane(1);
        } else if (event.key === Qt.Key_2 && !ctrl && !textActive) {
            workspaceDock.togglePane(2);
        } else if (event.key === Qt.Key_3 && !ctrl && !textActive) {
            workspaceDock.togglePane(3);
        } else if (event.key === Qt.Key_Z && !ctrl && !textActive) {
            workspaceDock.workspace.toggleZoom();
        } else if ((event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) && !textActive) {
            if (!root.anyModalOpen()) {
                workspaceDock.cycleFocus(event.key === Qt.Key_Backtab || shift);
            }
        } else if (event.key === Qt.Key_Slash && !ctrl && !textActive) {
            root.closeInlineBars();
            filterBar.openFilter();
        } else if ((event.key === Qt.Key_Y || (event.key === Qt.Key_C && ctrl)) && !textActive) {
            root.copyContextual();
        } else if (((event.key === Qt.Key_S && !ctrl) || (event.key === Qt.Key_E && ctrl)) && !textActive) {
            if (root.liveCapture.capturing) {
                root.liveCapture.stopCapture();
            } else if (!root.liveCapture.stopping) {
                if (root.liveCapture.captureStopped && root.liveCapture.captureInterface.length > 0) {
                    root.requestGuardedAction("restartCapture", qsTr("restarting capture"));
                } else {
                    root.requestGuardedAction("picker", qsTr("starting a new capture"));
                }
            }
        } else if (event.key === Qt.Key_I && !ctrl && !textActive) {
            root.requestGuardedAction("picker", qsTr("switching capture interface"));
        } else if (event.key === Qt.Key_F && !ctrl && !textActive) {
            workspaceDock.packetsPaneContent.toggleFollowing();
        } else if (event.key === Qt.Key_G && !ctrl && !textActive) {
            workspaceDock.packetsPaneContent.jumpToNewest();
        } else if (event.key === Qt.Key_Right && shift && !textActive) {
            root.openFollowStream();
        } else if (event.key === Qt.Key_Right && !textActive) {
            root.session.followCurrentStream();
        } else if ((event.key === Qt.Key_O || event.key === Qt.Key_F2) && !ctrl && !textActive) {
            settingsPopup.openPopup();
        } else if (event.key === Qt.Key_C && !ctrl && !textActive) {
            root.session.clearFilter();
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
            } else if (workspaceDock.isZoomed) {
                workspaceDock.workspace.toggleZoom();
            } else if (root.session.filter.length > 0) {
                root.session.clearFilter();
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
        property: "terminalSelectedFg"
        value: root.settings.resolveTerminalSelectedFg(root.capabilities)
    }

    Text {
        visible: !root.fits
        width: root.width
        text: qsTr("Resize terminal to at least 80 x 24. Q: quit")
        textFormat: Text.PlainText
        color: Theme.accentAmber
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
                following: workspaceDock.following
            }

            FilterBar {
                id: filterBar
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                suggestionModel: root.suggestionModel
                appliedFilter: root.session.filter
                filterHistory: root.settings.filterHistory
                suggestionsPopup: filterSuggestions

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

            Text {
                id: topRule
                visible: !Theme.hasSurfaceChrome
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.preferredHeight: visible ? 1 : 0
                text: filterSuggestions.visible ? "" : "─".repeat(Math.max(1, cockpit.width))
                textFormat: Text.PlainText
                color: {
                    if (findBar.visible) {
                        return findBar.accentColor;
                    }
                    if (gotoBar.visible) {
                        return Theme.borderFocus;
                    }
                    return filterBar.accentColor;
                }
                clip: true
            }

            WorkspaceDock {
                id: workspaceDock
                Layout.fillWidth: true
                Layout.fillHeight: true
                session: root.session
                settings: root.settings
                liveCapture: root.liveCapture
                packetBytes: root.packetBytes
                noMouse: root.app.noMouse
                wideLayout: cockpit.wideLayout
                shortcutsEnabled: root.fits && !root.anyTextBarActive() && !root.anyModalOpen() && !root.session.progressActive
                onFollowStreamDialogRequested: root.openFollowStream()
                onFieldActionRequested: (label, abbrev, filterExpr, value) => {
                    fieldActionPopup.openForField(label, abbrev, filterExpr, value, root.session.filter.length > 0);
                }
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
                modalActive: root.anyModalOpen()
            }
        }

        DimScrim {
            id: filterBackdrop
            objectName: "filterBackdrop"
            visible: filterSuggestions.visible && !root.anyModalOpen()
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
                    filterBar.filterInputItem.forceActiveFocus();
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
                filterBar.filterInputItem.forceActiveFocus();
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
        isZoomed: workspaceDock.isZoomed
        following: workspaceDock.following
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
            workspaceDock.applyLayoutPreset(preset);
        }
        onClosed: {
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    FollowStreamPopup {
        id: followStreamPopup
        followModel: root.followModel
        liveCapture: root.liveCapture
        totalPacketCount: root.session.totalCount
        onReportMessage: msg => root.session.report(msg)
        onFilterApplied: flt => {
            root.session.applyFilter(flt);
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
        session: root.session
        fileBrowser: root.fileBrowser
        settings: root.settings
        onFileOpened: path => {
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
            Qt.callLater(root.ensurePaneFocus);
        }
        onFileSaved: path => {
            const nextAction = root.pendingGuardedAction;
            const nextLabel = root.pendingGuardedLabel;
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
            if (nextAction.length > 0) {
                if (root.session.hasUnsavedData) {
                    root.pendingGuardedAction = nextAction;
                    root.pendingGuardedLabel = nextLabel;
                    unsavedCapturePopup.openPrompt(root.session.totalCount, nextLabel);
                } else {
                    root.executeGuardedActionNow(nextAction);
                }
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
            const composed = root.search.composeFieldFilter(root.session.filter, expr, action);
            root.session.applyFilter(composed);
            Qt.callLater(root.ensurePaneFocus);
        }
        onPrepareFilterRequested: (expr, action) => {
            const composed = root.search.composeFieldFilter(root.session.filter, expr, action);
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
        versionSummary: root.app.versionSummary
        onClosed: {
            Qt.callLater(root.ensurePaneFocus);
        }
    }

    CopyToast {
        id: copyToast
        owner: followStreamPopup.visible ? followStreamPopup : (fieldActionPopup.visible ? fieldActionPopup : null)
        suppressed: !root.fits || settingsPopup.visible || root.interfaces.pickerOpen || fileDialogPopup.visible || unsavedCapturePopup.visible || helpPopup.visible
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

    Connections {
        target: root.liveCapture
        function onGuardedStopFinished(actionId: string): void {
            if (root.pendingGuardedAction !== actionId) {
                return;
            }
            if (root.session.hasUnsavedData) {
                unsavedCapturePopup.openPrompt(root.session.totalCount, root.pendingGuardedLabel);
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
