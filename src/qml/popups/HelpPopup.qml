// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Popup {
    id: root

    property int scrollRow: 0
    property string versionSummary: ""

    readonly property var helpRows: ShortcutRegistry.helpRows

    function maxScrollOffset(): int {
        return Math.max(0, root.helpRows.length - Math.max(1, helpListView.height));
    }

    function openHelp(): void {
        root.scrollRow = 0;
        helpListView.currentIndex = 0;
        helpListView.contentY = 0;
        root.open();
    }

    function moveScroll(delta: int): void {
        const nextY = Math.max(0, Math.min(root.maxScrollOffset(), helpListView.contentY + delta));
        helpListView.contentY = nextY;
        root.scrollRow = nextY;
        helpListView.currentIndex = nextY;
    }

    anchors.centerIn: parent
    width: Math.min(parent ? Math.max(52, parent.width - 6) : 76, 84)
    height: Math.min(parent ? Math.max(14, parent.height - 4) : 24, 30)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

    Keys.onPressed: event => {
        const pageStep = Math.max(1, helpListView.height - 2);
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Question || event.key === Qt.Key_Q) {
            root.close();
        } else if (event.key === Qt.Key_Up || event.key === Qt.Key_K) {
            root.moveScroll(-1);
        } else if (event.key === Qt.Key_Down || event.key === Qt.Key_J) {
            root.moveScroll(1);
        } else if (event.key === Qt.Key_PageUp) {
            root.moveScroll(-pageStep);
        } else if (event.key === Qt.Key_PageDown) {
            root.moveScroll(pageStep);
        } else if (event.key === Qt.Key_Home) {
            root.moveScroll(-root.helpRows.length);
        } else if (event.key === Qt.Key_End) {
            root.moveScroll(root.helpRows.length);
        }
        event.accepted = true;
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
        border.style: Border.Single
        border.color: Theme.borderFocus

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
                    spacing: 2

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("ptyshark — Keyboard Shortcuts & Help")
                        textFormat: Text.PlainText
                        color: Theme.title
                        bold: true
                    }

                    Text {
                        text: qsTr("[?/Esc] Close")
                        textFormat: Text.PlainText
                        color: Theme.accentAmber
                        bold: true

                        MouseArea {
                            anchors.fill: parent
                            onClicked: root.close()
                        }
                    }
                }
            }

            Item {
                id: versionBar
                visible: root.versionSummary.length > 0
                anchors {
                    left: parent.left
                    right: parent.right
                    top: titleBar.bottom
                }
                height: root.versionSummary.length > 0 ? 1 : 0

                Rectangle {
                    anchors.fill: parent
                    color: Theme.chromeBg
                }

                Text {
                    anchors {
                        fill: parent
                        leftMargin: 2
                        rightMargin: 2
                    }
                    clip: true
                    text: root.versionSummary
                    textFormat: Text.PlainText
                    color: Theme.textSecondary
                }
            }

            Item {
                id: footerBar
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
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
                        text: qsTr("↑↓ / PgUp / PgDn: Scroll")
                        textFormat: Text.PlainText
                        color: Theme.textDim
                    }

                    Text {
                        text: {
                            const first = Math.min(root.helpRows.length, helpListView.contentY + 1);
                            const last = Math.min(root.helpRows.length, helpListView.contentY + Math.max(1, helpListView.height));
                            return qsTr("%1–%2/%3").arg(first).arg(last).arg(root.helpRows.length);
                        }
                        textFormat: Text.PlainText
                        color: Theme.hiFg
                    }
                }
            }

            ListView {
                id: helpListView
                objectName: "helpListView"
                anchors {
                    left: parent.left
                    right: parent.right
                    top: versionBar.bottom
                    bottom: footerBar.top
                    topMargin: 1
                    bottomMargin: 1
                }
                rightPadding: 1
                clip: true
                reuseItems: true
                focusPolicy: Qt.NoFocus
                model: root.visible ? root.helpRows : []
                currentIndex: root.scrollRow

                delegate: Item {
                    id: helpRowDelegate
                    required property int index
                    required property var modelData
                    readonly property bool isHeader: Boolean(helpRowDelegate.modelData.isHeader)

                    width: Math.max(1, helpListView.width - helpListView.rightPadding)
                    height: 1

                    RowLayout {
                        anchors {
                            fill: parent
                            leftMargin: 2
                            rightMargin: 2
                        }
                        spacing: 2

                        Text {
                            visible: helpRowDelegate.isHeader
                            Layout.fillWidth: true
                            text: helpRowDelegate.modelData.desc
                            textFormat: Text.PlainText
                            color: Theme.accentCyan
                            bold: true
                        }

                        Text {
                            visible: !helpRowDelegate.isHeader
                            Layout.preferredWidth: 20
                            Layout.minimumWidth: 20
                            clip: true
                            text: helpRowDelegate.modelData.key
                            textFormat: Text.PlainText
                            color: Theme.accentAmber
                            bold: true
                        }

                        Text {
                            visible: !helpRowDelegate.isHeader
                            Layout.fillWidth: true
                            Layout.preferredWidth: 0
                            clip: true
                            text: helpRowDelegate.modelData.desc
                            textFormat: Text.PlainText
                            color: Theme.textPrimary
                        }
                    }
                }
            }
        }
    }
}
