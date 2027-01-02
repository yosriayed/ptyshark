// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    required property AppContext app
    required property CaptureSession session
    required property SettingsStore settings
    required property InterfaceListModel interfaces
    required property LiveCaptureController liveCapture
    required property FollowStreamModel followModel
    required property FileBrowserModel fileBrowser
    required property PacketSearchController search
    required property RunSessionController runSession
    required property bool fits
    required property bool anyModalOpen

    property string pendingGuardedAction: ""
    property string pendingGuardedLabel: ""
    property bool pendingInitialPicker: false

    readonly property bool followNativeMouseMode: followStreamPopup.visible && followStreamPopup.nativeMouseMode

    signal restoreFocusRequested
    signal layoutPresetSelected(int preset)
    signal prepareFilterRequested(string expression)
    signal captureToggleRequested

    function executeGuardedActionNow(actionId: string): void {
        if (actionId === "quit") {
            Qt.quit();
        } else if (actionId === "open") {
            openCapturePopup.openForLoad();
        } else if (actionId === "picker") {
            interfacePicker.openPicker();
        } else if (actionId === "restartCapture") {
            root.liveCapture.restartCapture();
        } else if (actionId === "rerun") {
            root.runSession.rerun();
        }
    }

    function requestGuardedAction(actionId: string, label: string): void {
        if (root.liveCapture.stopping) {
            root.session.report(qsTr("Waiting for live capture to stop…"));
            return;
        }
        if (!root.session.hasUnsavedData) {
            root.executeGuardedActionNow(actionId);
            return;
        }
        root.pendingGuardedAction = actionId;
        root.pendingGuardedLabel = label;
        if (root.liveCapture.capturing) {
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
        saveCapturePopup.openForSave();
    }

    function openFollowStream(): void {
        if (root.session.selectedRow >= 0) {
            followStreamPopup.openForCurrentPacket();
        }
    }

    function closeFollowStream(): void {
        if (followStreamPopup.visible) {
            followStreamPopup.close();
        }
    }

    function openSettings(): void {
        settingsPopup.openPopup();
    }

    function openHelp(): void {
        helpPopup.openHelp();
    }

    function openFieldAction(label: string, filterExpr: string, value: string): void {
        fieldActionPopup.openForField(label, filterExpr, value, root.session.filter.length > 0);
    }

    function openInitialPickerIfRequested(): void {
        if (!root.app.openPickerOnStartup) {
            return;
        }
        if (root.fits) {
            root.pendingInitialPicker = false;
            interfacePicker.openPicker();
        } else {
            root.pendingInitialPicker = true;
        }
    }

    function syncViewportGuard(): void {
        tooSmallOverlay.confirmDiscardQuit = false;
        if (!root.fits) {
            if (!tooSmallOverlay.visible) {
                tooSmallOverlay.open();
            }
        } else {
            if (tooSmallOverlay.visible) {
                tooSmallOverlay.close();
            }
            if (root.pendingInitialPicker && !interfacePicker.visible) {
                root.pendingInitialPicker = false;
                interfacePicker.openPicker();
            }
        }
    }

    onAnyModalOpenChanged: {
        if (!root.anyModalOpen) {
            Qt.callLater(root.restoreFocusRequested);
        }
    }

    onFitsChanged: root.syncViewportGuard()

    InterfacePicker {
        id: interfacePicker
        objectName: "interfacePicker"
        interfaces: root.interfaces
        liveCapture: root.liveCapture
    }

    SettingsPopup {
        id: settingsPopup
        settings: root.settings
        onLayoutPresetSelected: preset => root.layoutPresetSelected(preset)
    }

    FollowStreamPopup {
        id: followStreamPopup
        followModel: root.followModel
        liveCapture: root.liveCapture
        search: root.search
        onReportMessage: msg => root.session.report(msg)
        onFilterApplied: flt => {
            root.session.applyFilter(flt);
        }
        onCaptureToggleRequested: root.captureToggleRequested()
    }

    OpenCapturePopup {
        id: openCapturePopup
        objectName: "openCapturePopup"
        session: root.session
        fileBrowser: root.fileBrowser
        settings: root.settings
        onFileOpened: path => {
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
        }
        onCancelled: {
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
        }
    }

    SaveCapturePopup {
        id: saveCapturePopup
        objectName: "saveCapturePopup"
        session: root.session
        fileBrowser: root.fileBrowser
        settings: root.settings
        runSession: root.runSession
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
            }
        }
        onCancelled: {
            root.pendingGuardedAction = "";
            root.pendingGuardedLabel = "";
        }
    }

    UnsavedCapturePopup {
        id: unsavedCapturePopup
        objectName: "unsavedCapturePopup"
        onSaveChosen: {
            saveCapturePopup.openForSave();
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
        }
    }

    FieldActionPopup {
        id: fieldActionPopup
        objectName: "fieldActionPopup"
        onApplyFilterRequested: (expr, action) => {
            const composed = root.search.composeFieldFilter(root.session.filter, expr, action);
            root.session.applyFilter(composed);
        }
        onPrepareFilterRequested: (expr, action) => {
            const composed = root.search.composeFieldFilter(root.session.filter, expr, action);
            root.prepareFilterRequested(composed);
        }
        onCopyTextRequested: text => {
            if (text.length > 0) {
                Clipboard.copy(text);
            }
        }
    }

    HelpPopup {
        id: helpPopup
        objectName: "helpPopup"
        versionSummary: root.app.versionSummary
    }

    CopyToast {
        id: copyToast
        owner: followStreamPopup.visible ? followStreamPopup : (fieldActionPopup.visible ? fieldActionPopup : null)
        suppressed: !root.fits || (root.anyModalOpen && !followStreamPopup.visible && !fieldActionPopup.visible)
    }

    Popup {
        id: tooSmallOverlay
        objectName: "tooSmallOverlay"
        property bool confirmDiscardQuit: false

        anchors.fill: parent
        modal: true
        dimBackground: false
        closePolicy: Popup.NoAutoClose
        initialFocusItem: tooSmallOverlay
        focusPolicy: Qt.StrongFocus

        Keys.onPressed: event => {
            const noCtrlAlt = (event.modifiers & (Qt.ControlModifier | Qt.AltModifier)) === 0;
            const shift = (event.modifiers & Qt.ShiftModifier) !== 0;
            if (event.key === Qt.Key_Q && noCtrlAlt) {
                if (!root.session.hasUnsavedData || (tooSmallOverlay.confirmDiscardQuit && (shift || event.text === "Q"))) {
                    Qt.quit();
                } else {
                    tooSmallOverlay.confirmDiscardQuit = true;
                }
            } else if (event.key === Qt.Key_Escape && tooSmallOverlay.confirmDiscardQuit) {
                tooSmallOverlay.confirmDiscardQuit = false;
            }
            event.accepted = true;
        }

        Rectangle {
            anchors.fill: parent
            color: Theme.bg

            Column {
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                }
                spacing: 1

                Text {
                    width: parent.width
                    text: qsTr("Resize terminal to at least %1 x %2. Q: quit").arg(LayoutMetrics.minTerminalWidth).arg(LayoutMetrics.minTerminalHeight)
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    color: Theme.accentAmber
                }

                Text {
                    visible: tooSmallOverlay.confirmDiscardQuit
                    width: parent.width
                    text: qsTr("Unsaved capture data (%1 pkts). Shift+Q: discard & quit · Esc: cancel").arg(root.session.totalCount)
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    color: Theme.accentRed
                    bold: true
                }
            }
        }
    }

    Connections {
        target: root.liveCapture
        function onCaptureStarted(): void {
            if (interfacePicker.visible) {
                interfacePicker.close();
            }
        }
        function onInterfacePickerRequested(): void {
            if (root.fits) {
                interfacePicker.openPicker();
            }
        }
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
        function onGuardedStopCancelled(actionId: string): void {
            if (root.pendingGuardedAction === actionId) {
                root.pendingGuardedAction = "";
                root.pendingGuardedLabel = "";
            }
        }
    }
}
