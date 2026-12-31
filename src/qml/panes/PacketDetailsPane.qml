// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    required property CaptureSession session
    required property PacketBytesController packetBytes
    property bool syncingByte: false
    property bool revealingField: false
    readonly property alias treeItem: protocol

    signal fieldScrollRequested(int line)
    signal followStreamDialogRequested
    signal fieldActionRequested(string label, string filterExpr, string value)

    function roleValue(map: var, role: string): var {
        return map ? map[role] : undefined;
    }

    function currentItemText(): string {
        const val = roleValue(protocol.currentItemData, "text");
        return val ? String(val) : "";
    }

    function expandToIndex(idx: var): void {
        root.revealingField = true;
        try {
            protocol.expandToIndex(idx);
        } finally {
            root.revealingField = false;
        }
    }

    function triggerCurrentFieldAction(): bool {
        const data = protocol.currentItemData;
        if (!data) {
            return false;
        }
        const idx = roleValue(data, "modelIndex");
        if (!idx) {
            return false;
        }
        const info = root.session.protocolFieldAction(idx);
        if (!info.valid || (info.filterExpr.length === 0 && info.value.length === 0)) {
            return false;
        }
        root.fieldActionRequested(info.label, info.filterExpr, info.value);
        return true;
    }

    function updateHighlight(): void {
        if (root.syncingByte || (!protocol.activeFocus && !root.revealingField)) {
            return;
        }
        const data = protocol.currentItemData;
        const idx = roleValue(data, "modelIndex");
        if (!idx) {
            root.packetBytes.clearFieldSelection();
            return;
        }
        const range = root.session.protocolFieldHighlight(idx);
        if (range.valid) {
            root.packetBytes.selectField(range.fieldStart, range.fieldLength, range.dataSourceIndex);
            root.fieldScrollRequested(Math.floor(range.fieldStart / 16));
        } else {
            root.packetBytes.clearFieldSelection();
        }
    }

    TreeView {
        id: protocol
        objectName: "protocol"
        anchors {
            fill: parent
            leftMargin: 1
            rightMargin: 1
        }
        model: root.session.protocol
        textColor: Theme.textPrimary
        selectionColor: protocol.activeFocus ? Theme.selectedBg : Theme.inactiveSelectedBg
        selectedTextColor: protocol.activeFocus ? Theme.selectedFg : Theme.inactiveSelectedFg

        Keys.priority: Keys.BeforeItem
        Keys.onPressed: event => {
            const alt = (event.modifiers & Qt.AltModifier) !== 0;
            const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
            if (alt || ctrl) {
                return;
            }
            if (event.key === Qt.Key_A) {
                if (root.triggerCurrentFieldAction()) {
                    event.accepted = true;
                }
            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                const hasKids = Boolean(root.roleValue(protocol.currentItemData, "hasChildren"));
                if (!hasKids && root.triggerCurrentFieldAction()) {
                    event.accepted = true;
                }
            }
        }
        Keys.onRightPressed: event => {
            if ((event.modifiers & Qt.AltModifier) !== 0) {
                return;
            }
            if ((event.modifiers & Qt.ShiftModifier) !== 0) {
                root.followStreamDialogRequested();
                event.accepted = true;
            }
        }

        onActiveFocusChanged: {
            if (protocol.activeFocus) {
                root.updateHighlight();
            }
        }
        onCurrentItemDataChanged: root.updateHighlight()
        onContextMenuRequested: root.triggerCurrentFieldAction()
    }
}
