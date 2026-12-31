// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Popup {
    id: root

    property bool suppressed: false
    property string toastText: ""

    function show(msg: string): void {
        root.toastText = msg;
        toastTimer.restart();
        if (!root.suppressed) {
            root.open();
        }
    }

    anchors.horizontalCenter: parent ? parent.horizontalCenter : undefined
    anchors.bottom: parent ? parent.bottom : undefined
    anchors.bottomMargin: root.owner ? 4 : 3
    width: Math.min((parent ? parent.width : 80) - 4, toastRow.implicitWidth + 2)
    height: 1
    modal: false
    dimBackground: false
    closePolicy: Popup.NoAutoClose
    focusPolicy: Qt.NoFocus

    onSuppressedChanged: {
        if (root.suppressed && root.visible) {
            root.close();
        } else if (!root.suppressed && toastTimer.running && !root.visible) {
            root.open();
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.hasSurfaceChrome ? Theme.chromeBg : Theme.selectedBg

        Row {
            id: toastRow
            anchors {
                left: parent.left
                top: parent.top
            }
            spacing: 1

            Text {
                text: "▌"
                textFormat: Text.PlainText
                color: Theme.hasSurfaceChrome ? Theme.accentGreen : Theme.selectedFg
            }

            Text {
                text: "✓"
                textFormat: Text.PlainText
                color: Theme.hasSurfaceChrome ? Theme.accentGreen : Theme.selectedFg
                bold: true
            }

            Text {
                text: root.toastText
                textFormat: Text.PlainText
                color: Theme.hasSurfaceChrome ? Theme.textPrimary : Theme.selectedFg
                bold: true
            }
        }
    }

    Timer {
        id: toastTimer
        interval: 2000
        repeat: false
        onTriggered: root.close()
    }

    Connections {
        target: Clipboard
        function onCopyRequested(text: string): void {
            if (!text || text.length === 0) {
                return;
            }
            let preview = text.trim();
            if (preview.indexOf("\n") !== -1) {
                let lineCount = 1;
                let pos = text.indexOf("\n");
                while (pos !== -1) {
                    lineCount++;
                    pos = text.indexOf("\n", pos + 1);
                }
                root.show(qsTr("Copied to clipboard (%1 lines)").arg(lineCount));
            } else {
                if (preview.length > 25) {
                    preview = preview.substring(0, 22) + "...";
                }
                root.show(preview.length > 0 ? qsTr("Copied to clipboard: %1").arg(preview) : qsTr("Copied to clipboard"));
            }
        }
    }
}
