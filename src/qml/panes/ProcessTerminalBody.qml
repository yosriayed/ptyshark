// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import QmlTui.PtyView
import Ptyshark

Item {
    id: root

    required property RunSessionController runSession
    property var ansiPalette: []

    readonly property bool ptyFocused: pty.activeFocus
    readonly property bool ptyRunning: pty.running
    readonly property string terminalTitle: pty.title
    readonly property Item focusTarget: pty

    signal unfocusRequested

    function focusTerminal(): void {
        pty.forceActiveFocus();
    }

    function startChild(): void {
        pty.clearScrollback();
        pty.start();
    }

    function terminateChild(): void {
        if (pty.running) {
            pty.terminate();
        }
    }

    function killChild(): void {
        if (pty.running) {
            pty.kill();
        }
    }

    function scrollUp(lines: int): void {
        pty.scrollOffset = Math.min(pty.scrollbackSize, pty.scrollOffset + lines);
    }

    function scrollDown(lines: int): void {
        pty.scrollOffset = Math.max(0, pty.scrollOffset - lines);
    }

    Component.onDestruction: pty.kill()

    Connections {
        target: root.runSession
        function onLaunchChildRequested(): void {
            root.startChild();
        }
    }

    PtyView {
        id: pty
        objectName: "processPty"
        anchors.fill: parent
        program: root.runSession.program
        arguments: root.runSession.arguments
        workingDirectory: root.runSession.workingDirectory
        environment: root.runSession.childEnvironment
        inheritEnvironment: true
        autoStart: false
        textColor: QmlTui.defaultColor
        backgroundColor: "transparent"
        palette: root.ansiPalette
        scrollbackLimit: 10000
        scrollBarVisible: true
        allowTitleChanges: true
        allowClipboardWrite: false
        allowNotifications: false
        focusPolicy: Qt.StrongFocus

        Keys.priority: Keys.BeforeItem
        Keys.onPressed: event => {
            const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
            const shift = (event.modifiers & Qt.ShiftModifier) !== 0;
            if (event.key === Qt.Key_Backtab || (shift && event.key === Qt.Key_Tab) || (ctrl && event.key === Qt.Key_Backslash)) {
                root.unfocusRequested();
                event.accepted = true;
            } else if (shift && event.key === Qt.Key_PageUp) {
                root.scrollUp(Math.max(1, pty.height - 2));
                event.accepted = true;
            } else if (shift && event.key === Qt.Key_PageDown) {
                root.scrollDown(Math.max(1, pty.height - 2));
                event.accepted = true;
            }
        }

        onStarted: root.runSession.notifyChildStarted(pty.processId)
        onFinished: exitCode => root.runSession.notifyChildFinished(exitCode)
        onErrorOccurred: err => root.runSession.notifyChildError(err)
    }
}
