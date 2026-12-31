// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

ModalDialog {
    id: root

    property int packetCount: 0
    property string actionDescription: qsTr("continuing")
    property int selectedButton: 0 // 0 = Save, 1 = Discard, 2 = Cancel

    signal saveChosen
    signal discardChosen
    signal cancelChosen

    function openPrompt(count: int, actionLabel: string): void {
        root.packetCount = count;
        root.actionDescription = actionLabel;
        root.selectedButton = 0;
        root.open();
    }

    function activateSelected(): void {
        if (root.selectedButton === 0) {
            root.close();
            root.saveChosen();
        } else if (root.selectedButton === 1) {
            root.close();
            root.discardChosen();
        } else {
            root.close();
            root.cancelChosen();
        }
    }

    borderColor: Theme.accentAmber
    preferredWidth: 68
    minWidth: 44
    horizontalMargin: 6
    height: parent ? Math.max(1, Math.min(parent.height, Math.max(8, promptText.implicitHeight + 7))) : Math.max(8, promptText.implicitHeight + 7)
    showFooter: false
    closePolicy: Popup.CloseOnOutsideClick
    initialFocusItem: root

    onRejected: {
        root.cancelChosen();
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_C) {
            root.close();
            root.cancelChosen();
        } else if (event.key === Qt.Key_S) {
            root.close();
            root.saveChosen();
        } else if (event.key === Qt.Key_D) {
            root.close();
            root.discardChosen();
        } else if (event.key === Qt.Key_Left || event.key === Qt.Key_Backtab) {
            root.selectedButton = (root.selectedButton + 2) % 3;
        } else if (event.key === Qt.Key_Right || event.key === Qt.Key_Tab) {
            root.selectedButton = (root.selectedButton + 1) % 3;
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.activateSelected();
        }
        event.accepted = true;
    }

    titleContent: RowLayout {
        anchors.fill: parent

        Text {
            Layout.fillWidth: true
            text: qsTr("Unsaved Live Capture")
            textFormat: Text.PlainText
            color: Theme.accentAmber
            bold: true
        }

        Text {
            text: qsTr("[Esc] Cancel")
            textFormat: Text.PlainText
            color: Theme.textDim
        }
    }

    Column {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            topMargin: 1
            leftMargin: 2
            rightMargin: 2
        }
        spacing: 1

        Text {
            id: promptText
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("Capture has %1 unsaved packets. Save before %2?").arg(root.packetCount).arg(root.actionDescription)
            textFormat: Text.PlainText
            color: Theme.textPrimary
            bold: true
        }

        Row {
            spacing: 2

            SelectablePill {
                text: "[" + "S" + "] " + qsTr("Save…")
                selected: root.selectedButton === 0
                inactiveColor: Theme.accentGreen
                boldWhenInactive: true
                horizontalPadding: 2
                deferClick: true
                onClicked: {
                    root.selectedButton = 0;
                    root.activateSelected();
                }
            }

            SelectablePill {
                text: "[" + "D" + "] " + qsTr("Discard")
                selected: root.selectedButton === 1
                inactiveColor: Theme.accentRed
                boldWhenInactive: true
                horizontalPadding: 2
                deferClick: true
                onClicked: {
                    root.selectedButton = 1;
                    root.activateSelected();
                }
            }

            SelectablePill {
                text: "[" + "Esc" + "] " + qsTr("Cancel")
                selected: root.selectedButton === 2
                inactiveColor: Theme.textSecondary
                boldWhenInactive: true
                horizontalPadding: 2
                deferClick: true
                onClicked: {
                    root.selectedButton = 2;
                    root.activateSelected();
                }
            }
        }
    }
}
