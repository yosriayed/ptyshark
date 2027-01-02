// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    required property RunSessionController runSession
    property var ansiPalette: []

    readonly property bool ptyFocused: terminalBody.ptyFocused
    readonly property bool ptyRunning: terminalBody.ptyRunning
    readonly property string terminalTitle: terminalBody.terminalTitle
    readonly property Item focusTarget: terminalBody.focusTarget

    signal unfocusRequested
    signal rerunRequested
    signal toggleProcessFilterRequested

    function focusTerminal(): void {
        terminalBody.focusTerminal();
    }

    function terminateChild(): void {
        terminalBody.terminateChild();
    }

    function killChild(): void {
        terminalBody.killChild();
    }

    readonly property string stateBadge: {
        switch (root.runSession.state) {
        case Ptyshark.RunState.WaitingForCapture:
            return qsTr("… Arming capture");
        case Ptyshark.RunState.Running:
            return qsTr("● Running");
        case Ptyshark.RunState.Draining:
            return qsTr("… Draining");
        case Ptyshark.RunState.Exited:
            return qsTr("■ Exit %1").arg(root.runSession.exitCode);
        case Ptyshark.RunState.Failed:
            return qsTr("✗ Failed");
        default:
            return qsTr("○ Idle");
        }
    }

    readonly property color stateColor: {
        switch (root.runSession.state) {
        case Ptyshark.RunState.Running:
            return Theme.accentGreen;
        case Ptyshark.RunState.WaitingForCapture:
        case Ptyshark.RunState.Draining:
            return Theme.accentAmber;
        case Ptyshark.RunState.Exited:
            return root.runSession.exitCode === 0 ? Theme.accentCyan : Theme.accentRed;
        case Ptyshark.RunState.Failed:
            return Theme.accentRed;
        default:
            return Theme.textDim;
        }
    }

    // Status strip
    Item {
        id: statusStrip
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
        }
        height: visible ? 1 : 0
        visible: root.height >= 2

        Rectangle {
            anchors.fill: parent
            color: Theme.barBg
        }

        RowLayout {
            anchors {
                fill: parent
                leftMargin: 1
                rightMargin: 1
            }
            spacing: 2

            Text {
                Layout.minimumWidth: implicitWidth
                text: root.stateBadge
                textFormat: Text.PlainText
                color: root.stateColor
                bold: true
            }

            Text {
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                clip: true
                text: {
                    let info = root.runSession.commandDisplay;
                    if (root.runSession.errorMessage.length > 0) {
                        info += " · " + root.runSession.errorMessage;
                    }
                    return info;
                }
                textFormat: Text.PlainText
                color: root.runSession.errorMessage.length > 0 ? Theme.accentRed : Theme.textSecondary
            }

            Text {
                visible: root.runSession.childPid > 0
                Layout.minimumWidth: visible ? implicitWidth : 0
                text: qsTr("PID %1").arg(String(root.runSession.childPid))
                textFormat: Text.PlainText
                color: Theme.textDim
            }

            Text {
                visible: root.runSession.decryptedKeyCount > 0 || root.runSession.decryptActive
                Layout.minimumWidth: visible ? implicitWidth : 0
                text: root.runSession.decryptedKeyCount > 0 ? qsTr("TLS: %1 keys").arg(root.runSession.decryptedKeyCount) : qsTr("TLS armed")
                textFormat: Text.PlainText
                color: Theme.accentGreen
                bold: root.runSession.decryptedKeyCount > 0
            }

            Row {
                spacing: 2

                ActionPill {
                    visible: root.runSession.canRerun
                    keyText: "[R]"
                    labelText: qsTr("Re-run")
                    labelColor: Theme.accentGreen
                    onActivated: root.rerunRequested()
                }

                ActionPill {
                    visible: root.runSession.childPid > 0 && root.runSession.processLookupSupported
                    keyText: "[P]"
                    labelText: root.runSession.processFilterActive ? qsTr("PID Only") : qsTr("All Traffic")
                    labelColor: root.runSession.processFilterActive ? Theme.accentCyan : Theme.textDim
                    onActivated: root.toggleProcessFilterRequested()
                }

                Text {
                    visible: root.ptyFocused && root.ptyRunning
                    text: qsTr("[Shift+Tab] Panes")
                    textFormat: Text.PlainText
                    color: Theme.accentAmber
                    bold: true
                }
            }
        }
    }

    ProcessTerminalBody {
        id: terminalBody
        anchors {
            left: parent.left
            right: parent.right
            top: statusStrip.bottom
            bottom: parent.bottom
        }
        runSession: root.runSession
        ansiPalette: root.ansiPalette
        onUnfocusRequested: root.unfocusRequested()
    }
}
