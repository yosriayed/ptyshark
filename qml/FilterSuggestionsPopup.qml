// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Item {
    id: root

    property var suggestions: []
    property int selectedIndex: 0
    property int tokenStart: 0
    property int tokenLength: 0
    property bool userNavigated: false
    property bool popupOpen: false
    property bool filterActive: false
    readonly property bool showBadge: suggestionList.width >= 55

    signal suggestionAccepted(string text, int tokenStart, int tokenLength)

    function setSuggestions(list: var, tStart: int, tLen: int, forceOpen: bool): void {
        root.suggestions = list || [];
        root.tokenStart = tStart;
        root.tokenLength = tLen;
        root.selectedIndex = 0;
        root.userNavigated = false;
        if (root.suggestions.length === 0) {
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
        if (!root.suggestions || root.suggestions.length === 0) {
            return;
        }
        root.userNavigated = true;
        if (root.selectedIndex < root.suggestions.length - 1) {
            root.selectedIndex++;
        } else {
            root.selectedIndex = 0;
        }
    }

    function selectPrevious(): void {
        if (!root.suggestions || root.suggestions.length === 0) {
            return;
        }
        root.userNavigated = true;
        if (root.selectedIndex > 0) {
            root.selectedIndex--;
        } else {
            root.selectedIndex = root.suggestions.length - 1;
        }
    }

    function acceptCurrent(): void {
        if (!root.suggestions || root.suggestions.length === 0) {
            return;
        }
        if (root.selectedIndex >= 0 && root.selectedIndex < root.suggestions.length) {
            acceptIndex(root.selectedIndex);
        }
    }

    function acceptIndex(idx: int): void {
        if (!root.suggestions || idx < 0 || idx >= root.suggestions.length) {
            return;
        }
        const item = root.suggestions[idx];
        root.suggestionAccepted(item.text, root.tokenStart, root.tokenLength);
    }

    function categoryColor(cat: int): color {
        if (cat === Wstui.SuggestionCategory.Operator || cat === Wstui.SuggestionCategory.Logical) {
            return Theme.accentAmber;
        }
        if (cat === Wstui.SuggestionCategory.Function) {
            return Theme.accentPurple;
        }
        if (cat === Wstui.SuggestionCategory.Protocol) {
            return Theme.accentCyan;
        }
        return Theme.accentGreen;
    }

    visible: root.filterActive && root.popupOpen && root.suggestions && root.suggestions.length > 0
    z: 10

    Box {
        id: popupBox
        anchors.fill: parent
        active: true
        color: Theme.bg
        heading: qsTr("Suggestions")
        headingColor: Theme.accentCyan
        badge: root.suggestions.length > 0 ? qsTr("[%1 matches]").arg(root.suggestions.length) : ""
        badgeColor: Theme.accentGreen
        trailingTitle: qsTr("[Tab] Complete  [↑↓] Select  [Esc] Close")
        trailingTitleColor: Theme.accentAmber

        ListView {
            id: suggestionList
            anchors.fill: parent
            rightPadding: 1
            clip: true
            focusPolicy: Qt.NoFocus
            model: root.suggestions
            currentIndex: root.selectedIndex
            onCurrentIndexChanged: {
                if (root.selectedIndex !== currentIndex) {
                    root.selectedIndex = currentIndex;
                }
            }

            delegate: Item {
                id: itemDelegate
                required property int index
                required property var modelData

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
                        text: itemDelegate.isSelected ? "▶" : " "
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : "transparent"
                        bold: true
                    }

                    Text {
                        Layout.preferredWidth: 24
                        Layout.minimumWidth: 24
                        Layout.preferredHeight: 1
                        clip: true
                        text: itemDelegate.modelData.text || ""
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
                        text: itemDelegate.modelData.name || ""
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : Theme.textPrimary
                    }

                    Text {
                        visible: root.showBadge
                        Layout.preferredWidth: 26
                        Layout.minimumWidth: 26
                        Layout.preferredHeight: 1
                        clip: true
                        text: itemDelegate.modelData.type ? ("[" + itemDelegate.modelData.type + "]") : ""
                        textFormat: Text.PlainText
                        color: itemDelegate.isSelected ? Theme.selectedFg : root.categoryColor(itemDelegate.modelData.category)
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
    }
}
