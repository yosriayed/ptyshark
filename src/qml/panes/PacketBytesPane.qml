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
    readonly property alias scrollItem: bytes

    signal byteFieldMatched(var modelIndex)

    function resetScroll(): void {
        bytes.contentY = 0;
    }

    function scrollToLine(targetLine: int): void {
        if (targetLine < bytes.contentY || targetLine >= bytes.contentY + bytes.height) {
            bytes.contentY = Math.max(0, targetLine - 1);
        }
    }

    function activateByte(offset: int): void {
        if (offset < 0 || offset >= root.packetBytes.byteCount) {
            return;
        }
        root.syncingByte = true;
        try {
            const matched = root.session.selectByteAt(offset);
            root.byteFieldMatched(matched);
        } finally {
            root.syncingByte = false;
        }
        const line = Math.floor(offset / 16);
        if (line < bytes.contentY) {
            bytes.contentY = Math.max(0, line - 1);
        } else if (line >= bytes.contentY + bytes.height) {
            bytes.contentY = Math.max(0, Math.min(line, line - bytes.height + 2));
        }
    }

    // Multi-buffer data source tab strip (shown only when packet has > 1 data source)
    Row {
        id: dataSourceTabs
        objectName: "dataSourceTabs"
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            leftMargin: 1
        }
        height: visible ? 1 : 0
        visible: root.packetBytes.dataSourceCount > 1 && root.height >= 2
        spacing: 1
        clip: true

        Repeater {
            model: dataSourceTabs.visible ? root.packetBytes.dataSources : []
            delegate: Item {
                id: dsTabDelegate
                required property var modelData
                readonly property bool isActive: Number(dsTabDelegate.modelData.index) === root.packetBytes.activeDataSourceIndex

                implicitWidth: tabText.implicitWidth + 2
                implicitHeight: 1
                width: implicitWidth
                height: 1

                Rectangle {
                    anchors.fill: parent
                    color: dsTabDelegate.isActive ? Theme.selectedBg : "transparent"
                }

                Text {
                    id: tabText
                    anchors.centerIn: parent
                    text: dsTabDelegate.modelData.name + " (" + dsTabDelegate.modelData.length + " B)"
                    textFormat: Text.PlainText
                    color: dsTabDelegate.isActive ? Theme.selectedFg : Theme.textDim
                    bold: dsTabDelegate.isActive
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        bytes.contentY = 0;
                        root.packetBytes.setActiveDataSourceIndex(Number(dsTabDelegate.modelData.index));
                        bytes.focus = true;
                    }
                }
            }
        }
    }

    Text {
        id: bytesHeader
        anchors {
            left: parent.left
            right: parent.right
            top: dataSourceTabs.bottom
            leftMargin: 1
        }
        height: visible ? 1 : 0
        visible: root.height >= 1
        clip: true
        text: bytesView.headerTextForWidth(Math.max(1, root.width - 1))
        textFormat: Text.PlainText
        color: Theme.textDim
    }

    ScrollView {
        id: bytes
        objectName: "bytes"

        anchors {
            left: parent.left
            right: parent.right
            top: bytesHeader.bottom
            bottom: parent.bottom
            leftMargin: 1
        }
        rightPadding: 1
        contentHeight: bytesView.implicitHeight
        focusPolicy: Qt.StrongFocus
        clip: true

        Keys.onPressed: event => {
            if ((event.modifiers & Qt.AltModifier) !== 0) {
                return;
            }
            if (event.key === Qt.Key_BracketLeft && root.packetBytes.dataSourceCount > 1) {
                bytes.contentY = 0;
                root.packetBytes.prevDataSource();
                event.accepted = true;
                return;
            }
            if (event.key === Qt.Key_BracketRight && root.packetBytes.dataSourceCount > 1) {
                bytes.contentY = 0;
                root.packetBytes.nextDataSource();
                event.accepted = true;
                return;
            }
            const total = root.packetBytes.byteCount;
            if (total <= 0) {
                return;
            }
            const current = root.packetBytes.selectedByte >= 0 ? root.packetBytes.selectedByte : 0;
            if (event.key === Qt.Key_Right && !(event.modifiers & Qt.ShiftModifier)) {
                root.activateByte(Math.min(total - 1, current + 1));
                event.accepted = true;
            } else if (event.key === Qt.Key_Left) {
                root.activateByte(Math.max(0, current - 1));
                event.accepted = true;
            } else if (event.key === Qt.Key_Down) {
                root.activateByte(Math.min(total - 1, current + 16));
                event.accepted = true;
            } else if (event.key === Qt.Key_Up) {
                root.activateByte(Math.max(0, current - 16));
                event.accepted = true;
            } else if (event.key === Qt.Key_PageDown) {
                const step = Math.max(1, bytes.height - 2) * 16;
                root.activateByte(Math.min(total - 1, current + step));
                event.accepted = true;
            } else if (event.key === Qt.Key_PageUp) {
                const step = Math.max(1, bytes.height - 2) * 16;
                root.activateByte(Math.max(0, current - step));
                event.accepted = true;
            } else if (event.key === Qt.Key_Home) {
                root.activateByte(0);
                event.accepted = true;
            } else if (event.key === Qt.Key_End) {
                root.activateByte(Math.max(0, total - 1));
                event.accepted = true;
            }
        }

        PacketBytesView {
            id: bytesView
            source: root.packetBytes
            offsetColor: Theme.textDim
            textColor: Theme.textPrimary
            fieldFg: Theme.bytesFieldFg
            fieldBg: Theme.bytesFieldBg
            byteFg: Theme.bytesSelectedFg
            byteBg: Theme.bytesSelectedBg
        }
    }

    MouseArea {
        id: bytesMouseArea

        function handlePointer(px: int, py: int): void {
            bytes.focus = true;
            const offset = bytesView.byteOffsetAt(px, py + bytes.contentY);
            if (offset >= 0) {
                root.activateByte(offset);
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
                const maxScroll = Math.max(0, root.packetBytes.rowCount - bytes.height);
                bytes.contentY = Math.min(maxScroll, bytes.contentY + 1);
                event.accepted = true;
            }
        }
    }

    Connections {
        target: root.session
        function onSelectedPacketChanged(): void {
            if (root.packetBytes.selectedByte >= 0) {
                root.scrollToLine(Math.floor(root.packetBytes.selectedByte / 16));
            } else if (root.packetBytes.fieldStart >= 0 && root.packetBytes.fieldLength > 0) {
                root.scrollToLine(Math.floor(root.packetBytes.fieldStart / 16));
            } else {
                bytes.contentY = 0;
            }
        }
    }

    Connections {
        target: root.packetBytes
        function onHighlightChanged(): void {
            if (!root.syncingByte && root.packetBytes.selectedByte >= 0) {
                root.scrollToLine(Math.floor(root.packetBytes.selectedByte / 16));
            }
        }
    }
}
