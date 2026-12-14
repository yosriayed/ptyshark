// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

TreeView {
    id: protocol
    objectName: "protocol"

    required property CaptureController controller
    required property PacketBytesController packetBytes
    property bool syncingByte: false

    signal fieldScrollRequested(int line)
    signal followStreamDialogRequested

    function roleValue(map: var, role: string): var {
        return map ? map[role] : undefined;
    }

    function currentItemText(): string {
        const val = roleValue(protocol.currentItemData, "text");
        return val ? String(val) : "";
    }

    function updateHighlight(): void {
        if (protocol.syncingByte) {
            return;
        }
        const data = protocol.currentItemData;
        const fieldStart = roleValue(data, "fieldStart");
        const fieldLength = roleValue(data, "fieldLength");
        if (fieldStart !== undefined && fieldLength !== undefined && fieldLength > 0 && fieldStart >= 0) {
            protocol.packetBytes.selectField(fieldStart, fieldLength);
            protocol.fieldScrollRequested(Math.floor(fieldStart / 16));
        } else {
            protocol.packetBytes.clearFieldSelection();
        }
    }

    model: protocol.controller.protocol
    textColor: Theme.textPrimary
    selectionColor: Theme.selectedBg
    selectedTextColor: Theme.selectedFg

    Keys.priority: Keys.BeforeItem
    Keys.onRightPressed: event => {
        if ((event.modifiers & Qt.AltModifier) !== 0) {
            return;
        }
        if ((event.modifiers & Qt.ShiftModifier) !== 0) {
            protocol.followStreamDialogRequested();
            event.accepted = true;
        }
    }

    onCurrentItemDataChanged: updateHighlight()
    onCurrentIndexChanged: updateHighlight()
}
