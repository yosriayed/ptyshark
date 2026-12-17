// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Popup {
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

    anchors.centerIn: parent
    width: parent ? Math.max(1, Math.min(parent.width, Math.min(Math.max(44, parent.width - 6), 68))) : 64
    height: parent ? Math.max(1, Math.min(parent.height, Math.max(8, promptText.implicitHeight + 7))) : Math.max(8, promptText.implicitHeight + 7)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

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

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
        border.style: Border.Single
        border.color: Theme.accentAmber

        Item {
            anchors.fill: parent

            Item {
                id: titleBar
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                }
                height: 1

                Rectangle {
                    anchors.fill: parent
                    color: Theme.chromeBg
                }

                RowLayout {
                    anchors {
                        fill: parent
                        leftMargin: 2
                        rightMargin: 2
                    }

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
            }

            Column {
                anchors {
                    left: parent.left
                    right: parent.right
                    top: titleBar.bottom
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

                    Repeater {
                        model: [
                            {
                                idx: 0,
                                key: "S",
                                label: qsTr("Save…"),
                                accent: Theme.accentGreen
                            },
                            {
                                idx: 1,
                                key: "D",
                                label: qsTr("Discard"),
                                accent: Theme.accentRed
                            },
                            {
                                idx: 2,
                                key: "Esc",
                                label: qsTr("Cancel"),
                                accent: Theme.textSecondary
                            }
                        ]

                        delegate: Item {
                            id: btnDelegate
                            required property var modelData
                            readonly property bool isSelected: root.selectedButton === btnDelegate.modelData.idx

                            implicitWidth: btnText.implicitWidth + 4
                            implicitHeight: 1
                            width: implicitWidth
                            height: 1

                            Rectangle {
                                anchors.fill: parent
                                color: btnDelegate.isSelected ? Theme.selectedBg : "transparent"
                            }

                            Text {
                                id: btnText
                                anchors.centerIn: parent
                                text: "[" + btnDelegate.modelData.key + "] " + btnDelegate.modelData.label
                                textFormat: Text.PlainText
                                color: btnDelegate.isSelected ? Theme.selectedFg : btnDelegate.modelData.accent
                                bold: true
                            }

                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    root.selectedButton = btnDelegate.modelData.idx;
                                    root.activateSelected();
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
