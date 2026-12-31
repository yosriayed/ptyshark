// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Popup {
    id: root

    property color borderColor: Theme.borderFocus
    property int preferredWidth: 76
    property int minWidth: 40
    property int horizontalMargin: 4
    property int preferredHeight: 20
    property int minHeight: 10
    property int verticalMargin: 4
    property bool showFooter: true

    property alias titleContent: titleSlot.data
    property alias footerContent: footerSlot.data
    default property alias bodyContent: bodyArea.data

    readonly property int bodyWidth: bodyArea.width
    readonly property int bodyHeight: bodyArea.height

    anchors.centerIn: parent
    width: parent ? Math.max(1, Math.min(parent.width, Math.min(Math.max(root.minWidth, parent.width - root.horizontalMargin), root.preferredWidth))) : root.preferredWidth
    height: parent ? Math.max(1, Math.min(parent.height, Math.min(Math.max(root.minHeight, parent.height - root.verticalMargin), root.preferredHeight))) : root.preferredHeight
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnOutsideClick
    initialFocusItem: root
    focusPolicy: Qt.StrongFocus

    Rectangle {
        id: dialogFrame
        anchors.fill: parent
        color: Theme.popupBg
        border.style: Border.Single
        border.color: root.borderColor

        Item {
            id: innerArea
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

                Item {
                    id: titleSlot
                    anchors {
                        fill: parent
                        leftMargin: 2
                        rightMargin: 2
                    }
                }
            }

            Item {
                id: footerBar
                visible: root.showFooter
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }
                height: root.showFooter ? 1 : 0

                Rectangle {
                    anchors.fill: parent
                    color: Theme.chromeBg
                }

                Item {
                    id: footerSlot
                    anchors {
                        fill: parent
                        leftMargin: 2
                        rightMargin: 2
                    }
                }
            }

            Item {
                id: bodyArea
                anchors {
                    left: parent.left
                    right: parent.right
                    top: titleBar.bottom
                    bottom: footerBar.top
                }
            }
        }
    }
}
