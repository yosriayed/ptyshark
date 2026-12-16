// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import QmlTui.Dock
import Ptyshark

Item {
    id: root

    required property CaptureSession session
    required property SettingsStore settings
    required property LiveCaptureController liveCapture
    required property PacketBytesController packetBytes
    required property bool noMouse
    required property bool wideLayout
    required property bool shortcutsEnabled

    property bool workspaceReady: false
    property bool applyingLayout: false

    readonly property alias workspace: dockWorkspace
    readonly property alias packetsPaneContent: packetsPaneView
    readonly property alias detailsPaneContent: detailsPaneView
    readonly property alias bytesPaneContent: bytesPaneView
    readonly property bool resizeMode: dockWorkspace.resizeMode
    readonly property bool isZoomed: dockWorkspace.zoomedPane !== null
    readonly property string zoomedTitle: dockWorkspace.zoomedPane ? dockWorkspace.zoomedPane.title : ""
    readonly property bool following: packetsPaneView.following
    readonly property string focusedPaneId: {
        if (packetsPaneView.activeFocus) {
            return "packets";
        }
        if (detailsPaneView.treeItem.activeFocus) {
            return "details";
        }
        if (bytesPaneView.scrollItem.activeFocus) {
            return "bytes";
        }
        return dockWorkspace.activePane ? dockWorkspace.activePane.paneId : "packets";
    }

    signal followStreamDialogRequested
    signal fieldActionRequested(string label, string abbrev, string filterExpr, string value)

    function activePaneItem(): Item {
        if (packetsPaneView.activeFocus) {
            return packetsPaneView;
        }
        if (detailsPaneView.treeItem.activeFocus) {
            return detailsPaneView.treeItem;
        }
        if (bytesPaneView.scrollItem.activeFocus) {
            return bytesPaneView.scrollItem;
        }
        return null;
    }

    function activePaneId(): string {
        if (packetsPaneView.activeFocus) {
            return "packets";
        }
        if (detailsPaneView.treeItem.activeFocus) {
            return "details";
        }
        if (bytesPaneView.scrollItem.activeFocus) {
            return "bytes";
        }
        return dockWorkspace.activePane ? dockWorkspace.activePane.paneId : "";
    }

    function focusFirstVisiblePane(): void {
        const ids = dockWorkspace.visiblePaneIds();
        if (ids.length > 0) {
            dockWorkspace.focusPane(ids[0]);
        } else {
            dockWorkspace.focusPane("packets");
        }
    }

    function ensurePaneFocus(): void {
        if (dockWorkspace.resizeMode) {
            return;
        }
        if (!activePaneItem()) {
            if (dockWorkspace.activePane && dockWorkspace.activePane.docked && dockWorkspace.activePane.visible) {
                dockWorkspace.focusPane(dockWorkspace.activePane);
            } else {
                focusFirstVisiblePane();
            }
        }
    }

    function cycleFocus(backwards: bool): void {
        if (!activePaneItem()) {
            focusFirstVisiblePane();
            return;
        }
        if (backwards) {
            dockWorkspace.focusPreviousPane();
        } else {
            dockWorkspace.focusNextPane();
        }
    }

    function togglePane(paneNumber: int): void {
        const paneId = paneNumber === 1 ? "packets" : (paneNumber === 2 ? "details" : "bytes");
        const pane = dockWorkspace.findPane(paneId);
        if (!pane) {
            return;
        }
        if (!pane.docked) {
            dockWorkspace.reopenPane(paneId, dockWorkspace.activePane, Dock.Bottom);
            return;
        }
        if (dockWorkspace.compactStacked) {
            dockWorkspace.focusPane(paneId);
            return;
        }
        const collapsed = dockWorkspace.collapsedPaneIds().indexOf(paneId) !== -1;
        root.applyingLayout = true;
        if (collapsed) {
            dockWorkspace.setPaneCollapsed(paneId, false);
            dockWorkspace.focusPane(paneId);
        } else if (dockWorkspace.visiblePaneIds().indexOf(paneId) === -1) {
            dockWorkspace.focusPane(paneId);
        } else {
            dockWorkspace.setPaneCollapsed(paneId, true);
        }
        root.applyingLayout = false;
    }

    function applyLayoutPreset(preset: int): void {
        const curActive = activePaneId();
        const hadFocus = activePaneItem() !== null;
        root.applyingLayout = true;
        const json = LayoutMetrics.buildPresetLayoutJson(preset, root.wideLayout, [], curActive);
        dockWorkspace.restoreLayout(json);
        root.applyingLayout = false;
        if (preset === Ptyshark.LayoutPreset.Auto) {
            root.settings.resetLayout();
        } else {
            root.settings.layoutPreset = preset;
            root.settings.layout = dockWorkspace.saveLayout();
        }
        if (hadFocus) {
            dockWorkspace.focusPane(curActive && curActive.length > 0 ? curActive : "packets");
        }
    }

    function persistCustomLayout(): void {
        if (!root.workspaceReady || root.applyingLayout) {
            return;
        }
        root.settings.layoutPreset = Ptyshark.LayoutPreset.Custom;
        root.settings.layout = dockWorkspace.saveLayout();
    }

    function restoreSavedLayout(): void {
        if (root.settings.layout.length > 0) {
            root.applyingLayout = true;
            if (!dockWorkspace.restoreLayout(root.settings.layout)) {
                root.settings.resetLayout();
            }
            root.applyingLayout = false;
        }
    }

    function saveCustomLayoutOnExit(): void {
        if (root.workspaceReady && root.settings.layoutPreset === Ptyshark.LayoutPreset.Custom) {
            root.settings.layout = dockWorkspace.saveLayout();
        }
    }

    function copyContextualText(): string {
        if (packetsPaneView.activeFocus) {
            return root.session.selectedPacketSummary();
        }
        if (detailsPaneView.treeItem.activeFocus) {
            return detailsPaneView.currentItemText();
        }
        if (bytesPaneView.scrollItem.activeFocus) {
            return root.packetBytes.selectedBytesHex();
        }
        return root.session.selectedPacketSummary();
    }

    function revealMatchedField(idx: var): void {
        detailsPaneView.expandToIndex(idx);
        if (root.packetBytes.fieldStart >= 0 && root.packetBytes.fieldLength > 0) {
            bytesPaneView.scrollToLine(Math.floor(root.packetBytes.fieldStart / 16));
        }
    }

    onWideLayoutChanged: {
        if (root.workspaceReady && root.settings.layoutPreset === Ptyshark.LayoutPreset.Auto) {
            const curActive = root.activePaneId();
            const hadFocus = root.activePaneItem() !== null;
            root.applyingLayout = true;
            dockWorkspace.restoreLayout(LayoutMetrics.buildPresetLayoutJson(Ptyshark.LayoutPreset.Auto, root.wideLayout, dockWorkspace.collapsedPaneIds(), curActive));
            root.applyingLayout = false;
            if (hadFocus) {
                dockWorkspace.focusPane(curActive && curActive.length > 0 ? curActive : "packets");
            }
        }
    }

    Item {
        id: resizeKeyTrap
        width: 0
        height: 0
        focusPolicy: dockWorkspace.resizeMode ? Qt.ClickFocus : Qt.NoFocus

        Keys.onPressed: event => {
            if (!dockWorkspace.resizeMode) {
                return;
            }
            const step = dockWorkspace.resizeStep;
            if (event.key === Qt.Key_Left || event.key === Qt.Key_H) {
                dockWorkspace.resizeActive(-step, 0);
            } else if (event.key === Qt.Key_Right || event.key === Qt.Key_L) {
                dockWorkspace.resizeActive(step, 0);
            } else if (event.key === Qt.Key_Up || event.key === Qt.Key_K) {
                dockWorkspace.resizeActive(0, -step);
            } else if (event.key === Qt.Key_Down || event.key === Qt.Key_J) {
                dockWorkspace.resizeActive(0, step);
            } else if (event.key === Qt.Key_Escape || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                dockWorkspace.resizeMode = false;
            }
            event.accepted = true;
        }
    }

    DockPalette {
        id: dockPalette
        borderColor: Theme.divLine
        activeBorderColor: Theme.divLine
        hoverBorderColor: Theme.hiFg
        resizeBorderColor: Theme.accentAmber
        titleColor: Theme.textSecondary
        activeTitleColor: Theme.accentCyan
        tabActiveFg: Theme.selectedFg
        tabActiveBg: Theme.selectedBg
        tabInactiveFg: Theme.textDim
        tabInactiveBg: "transparent"
        badgeFg: Theme.accentAmber
        badgeBg: "transparent"
        surfaceBg: "transparent"
        headerBg: Theme.chromeBg
        activeHeaderBg: Theme.activeHeaderBg
        handleColor: Theme.divLine
        activeHandleColor: Theme.accentAmber
    }

    DockWorkspace {
        id: dockWorkspace
        objectName: "workspace"
        anchors.fill: parent
        palette: dockPalette
        borderStyle: Dock.Single
        outerBorder: false
        headerMode: Dock.InlineBorder
        narrowPolicy: Dock.AutoCollapse
        collapsedIndicator: Dock.BottomBar
        interactive: !root.noMouse
        hoverEnabled: false
        dragDockingEnabled: !root.noMouse
        liveResize: true
        resizeStep: 2
        animationDuration: 0

        onLayoutChanged: {
            if (root.workspaceReady && !root.applyingLayout) {
                root.persistCustomLayout();
            }
        }

        onResizeModeChanged: {
            if (dockWorkspace.resizeMode) {
                resizeKeyTrap.forceActiveFocus();
            } else {
                if (root.workspaceReady && !root.applyingLayout) {
                    root.persistCustomLayout();
                }
                root.ensurePaneFocus();
            }
        }

        DockKeymap {
            id: dockKeymap
            target: dockWorkspace
            preset: DockKeymap.AltArrows
            enabled: root.shortcutsEnabled
        }

        DockSplit {
            id: rootSplit
            orientation: Qt.Vertical
            ratio: 0.48

            DockPane {
                id: packetsPane
                objectName: "packetsPane"
                paneId: "packets"
                title: packetsPane.active ? qsTr("▸ 1 Packet List") : qsTr("1 Packet List")
                closable: false
                preferredFocusItem: packetsPaneView
                Split.minimumHeight: 4
                Split.minimumWidth: 24
                Split.collapsible: true
                Split.collapsePriority: 0

                headerTrailing: Row {
                    spacing: 0

                    Text {
                        visible: root.liveCapture.capturing
                        text: packetsPaneView.following ? qsTr(" [Following] ") : qsTr(" [Scrolled] ")
                        textFormat: Text.PlainText
                        color: packetsPaneView.following ? Theme.accentGreen : Theme.accentAmber
                    }
                }

                PacketListPane {
                    id: packetsPaneView
                    anchors {
                        fill: parent
                        leftMargin: 1
                        rightMargin: 1
                    }
                    session: root.session
                    liveCapture: root.liveCapture
                    onPacketSelectionChanged: bytesPaneView.resetScroll()
                    onFollowStreamRequested: root.session.followCurrentStream()
                    onFollowStreamDialogRequested: root.followStreamDialogRequested()
                }
            }

            DockSplit {
                id: bottomSplit
                orientation: root.wideLayout ? Qt.Horizontal : Qt.Vertical
                Split.fillHeight: true
                Split.minimumHeight: 4

                DockPane {
                    id: detailsPane
                    objectName: "detailsPane"
                    paneId: "details"
                    title: detailsPane.active ? qsTr("▸ 2 Packet Details") : qsTr("2 Packet Details")
                    closable: false
                    preferredFocusItem: detailsPaneView.treeItem
                    Split.fillWidth: true
                    Split.minimumWidth: 36
                    Split.minimumHeight: 3
                    Split.collapsible: true
                    Split.collapsePriority: 1

                    headerTrailing: Row {
                        spacing: 0

                        Text {
                            visible: root.session.selectedFrame > 0
                            text: qsTr(" Frame #%1 ").arg(root.session.selectedFrame)
                            textFormat: Text.PlainText
                            color: Theme.accentCyan
                        }
                    }

                    PacketDetailsPane {
                        id: detailsPaneView
                        anchors.fill: parent
                        session: root.session
                        packetBytes: root.packetBytes
                        syncingByte: bytesPaneView.syncingByte
                        onFieldScrollRequested: line => bytesPaneView.scrollToLine(line)
                        onFollowStreamDialogRequested: root.followStreamDialogRequested()
                        onFieldActionRequested: (label, abbrev, filterExpr, value) => {
                            root.fieldActionRequested(label, abbrev, filterExpr, value);
                        }
                    }
                }

                DockPane {
                    id: bytesPane
                    objectName: "bytesPane"
                    paneId: "bytes"
                    title: bytesPane.active ? qsTr("▸ 3 Packet Bytes") : qsTr("3 Packet Bytes")
                    closable: false
                    preferredFocusItem: bytesPaneView.scrollItem
                    Split.preferredWidth: 76
                    Split.minimumWidth: 30
                    Split.minimumHeight: 3
                    Split.collapsible: true
                    Split.collapsePriority: 2

                    headerTrailing: Row {
                        spacing: 0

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
                            text: " " + summary + " "
                            textFormat: Text.PlainText
                            color: root.packetBytes.fieldLength > 0 ? Theme.accentCyan : Theme.accentAmber
                        }
                    }

                    PacketBytesPane {
                        id: bytesPaneView
                        anchors.fill: parent
                        session: root.session
                        packetBytes: root.packetBytes
                        onByteFieldMatched: idx => detailsPaneView.expandToIndex(idx)
                    }
                }
            }
        }
    }
}
