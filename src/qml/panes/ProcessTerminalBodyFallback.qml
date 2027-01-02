// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    required property RunSessionController runSession
    property var ansiPalette: []

    readonly property bool ptyFocused: false
    readonly property bool ptyRunning: false
    readonly property string terminalTitle: ""
    readonly property Item focusTarget: root

    signal unfocusRequested

    function focusTerminal(): void {
        root.forceActiveFocus();
    }

    function startChild(): void {
    }
    function terminateChild(): void {
    }
    function killChild(): void {
    }
    function scrollUp(lines: int): void {
    }
    function scrollDown(lines: int): void {
    }

    focusPolicy: Qt.StrongFocus

    Text {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            margins: 1
        }
        text: root.runSession.errorMessage.length > 0 ? root.runSession.errorMessage : qsTr("Embedded PTY terminal is unavailable on this build (use --run --wait).")
        textFormat: Text.PlainText
        color: Theme.textDim
        clip: true
    }
}
