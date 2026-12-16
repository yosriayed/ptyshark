// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    required property FilterSuggestionModel suggestionModel
    property int selectedIndex: 0
    property bool userNavigated: false
    property bool popupOpen: false
    property bool filterActive: false
    readonly property bool showBadge: suggestionList.width >= LayoutMetrics.suggestionsBadgeWidth

    signal suggestionAccepted(string text, int tokenStart, int tokenLength)

    function syncAfterModelUpdate(forceOpen: bool): void {
        root.selectedIndex = 0;
        root.userNavigated = false;
        if (root.suggestionModel.count === 0) {
            root.popupOpen = false;
        } else if (forceOpen) {
            root.popupOpen = true;
        }
    }

    function dismiss(): void {
        root.popupOpen = false;
        root.userNavigated = false;
    }

    function selectNext(): void {
        const count = root.suggestionModel.count;
        if (count === 0) {
            return;
        }
        root.userNavigated = true;
        root.selectedIndex = (root.selectedIndex + 1) % count;
    }

    function selectPrevious(): void {
        const count = root.suggestionModel.count;
        if (count === 0) {
            return;
        }
        root.userNavigated = true;
        root.selectedIndex = (root.selectedIndex + count - 1) % count;
    }

    function acceptCurrent(): void {
        const count = root.suggestionModel.count;
        if (count === 0) {
            return;
        }
        if (root.selectedIndex >= 0 && root.selectedIndex < count) {
            acceptIndex(root.selectedIndex);
        }
    }

    function acceptIndex(idx: int): void {
        if (idx < 0 || idx >= root.suggestionModel.count) {
            return;
        }
        const text = root.suggestionModel.textAt(idx);
        if (text.length > 0) {
            root.suggestionAccepted(text, root.suggestionModel.tokenStart, root.suggestionModel.tokenLength);
        }
    }

    function categoryColor(cat: int): color {
        if (cat === Ptyshark.SuggestionCategory.Operator || cat === Ptyshark.SuggestionCategory.Logical) {
            return Theme.accentAmber;
        }
        if (cat === Ptyshark.SuggestionCategory.Function) {
            return Theme.accentPurple;
        }
        if (cat === Ptyshark.SuggestionCategory.Protocol) {
            return Theme.accentCyan;
        }
        return Theme.accentGreen;
    }

    visible: root.filterActive && root.popupOpen && root.suggestionModel.count > 0
    z: 10

    Rectangle {
        anchors.fill: parent
        color: Theme.bg

        // Header strip (y + 0 so first suggestion row lands cleanly at y + 1)
        Item {
            id: headerStrip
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

            Text {
                anchors {
                    left: parent.left
                    top: parent.top
                }
                text: "▌"
                textFormat: Text.PlainText
                color: Theme.borderFocus
            }

            Row {
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                    leftMargin: 1
                    rightMargin: 1
                }
                spacing: 1

                Text {
                    text: qsTr("Suggestions")
                    textFormat: Text.PlainText
                    color: Theme.accentCyan
                    bold: true
                }

                Text {
                    visible: root.suggestionModel.count > 0
                    text: qsTr("[%1 matches]").arg(root.suggestionModel.count)
                    textFormat: Text.PlainText
                    color: Theme.accentGreen
                }
            }
        }

        ListView {
            id: suggestionList
            anchors {
                left: parent.left
                right: parent.right
                top: headerStrip.bottom
                bottom: bottomRule.top
            }
            rightPadding: 1
            clip: true
            focusPolicy: Qt.NoFocus
            model: root.suggestionModel
            currentIndex: root.selectedIndex
            onCurrentIndexChanged: {
                if (root.selectedIndex !== currentIndex) {
                    root.selectedIndex = currentIndex;
                }
            }

            delegate: Item {
                id: itemDelegate
                required property int index
                required property string text
                required property string name
                required property string type
                required property int category

                readonly property bool isSelected: itemDelegate.index === root.selectedIndex

                width: Math.max(1, suggestionList.width - suggestionList.rightPadding)
                height: 1

                Rectangle {
                    anchors.fill: parent
                    color: itemDelegate.isSelected ? Theme.selectedBg : "transparent"
                }

                RowLayout {
                    anchors.fill: parent
                    leftPadding: 1
                    rightPadding: 1
                    spacing: 1

                    Text {
                        Layout.preferredWidth: 2
                        Layout.minimumWidth: 2
                        Layout.preferredHeight: 1
                        text: itemDelegate.isSelected ? "▸" : " "
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : "transparent"
                        bold: true
                    }

                    Text {
                        Layout.preferredWidth: 24
                        Layout.minimumWidth: 24
                        Layout.preferredHeight: 1
                        clip: true
                        text: itemDelegate.text
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : Theme.accentCyan
                        bold: true
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        Layout.minimumWidth: 10
                        Layout.preferredHeight: 1
                        clip: true
                        text: itemDelegate.name
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : Theme.textPrimary
                    }

                    Text {
                        visible: root.showBadge
                        Layout.preferredWidth: 26
                        Layout.minimumWidth: 26
                        Layout.preferredHeight: 1
                        clip: true
                        text: itemDelegate.type.length > 0 ? ("[" + itemDelegate.type + "]") : ""
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : root.categoryColor(itemDelegate.category)
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: {
                        Qt.callLater(root.acceptIndex, itemDelegate.index);
                    }
                }
            }
        }

        Text {
            id: bottomRule
            anchors {
                left: parent.left
                right: parent.right
                bottom: parent.bottom
            }
            height: 1
            text: "─".repeat(Math.max(1, width))
            textFormat: Text.PlainText
            color: Theme.borderFocus
            clip: true
        }
    }
}
