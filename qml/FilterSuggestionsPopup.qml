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
    readonly property bool showBadge: suggestionList.width >= 55

    signal suggestionAccepted(string text, int tokenStart, int tokenLength)
    signal dismissed()

    visible: root.popupOpen && root.suggestions && root.suggestions.length > 0
    z: 10

    function setSuggestions(list, tStart, tLen, tok) {
        root.suggestions = list || []
        root.tokenStart = (tStart !== undefined && tStart !== null) ? tStart : 0
        root.tokenLength = (tLen !== undefined && tLen !== null) ? tLen : 0
        root.selectedIndex = 0
        root.userNavigated = false
        root.popupOpen = (root.suggestions.length > 0)
    }

    function dismiss() {
        root.popupOpen = false
        root.userNavigated = false
        root.dismissed()
    }

    function selectNext() {
        if (!root.suggestions || root.suggestions.length === 0) return
        root.userNavigated = true
        if (root.selectedIndex < root.suggestions.length - 1) {
            root.selectedIndex++
        } else {
            root.selectedIndex = 0
        }
    }

    function selectPrevious() {
        if (!root.suggestions || root.suggestions.length === 0) return
        root.userNavigated = true
        if (root.selectedIndex > 0) {
            root.selectedIndex--
        } else {
            root.selectedIndex = root.suggestions.length - 1
        }
    }

    function acceptCurrent() {
        if (!root.suggestions || root.suggestions.length === 0) return
        if (root.selectedIndex >= 0 && root.selectedIndex < root.suggestions.length) {
            acceptIndex(root.selectedIndex)
        }
    }

    function acceptIndex(idx) {
        if (!root.suggestions || idx < 0 || idx >= root.suggestions.length) return
        const item = root.suggestions[idx]
        root.suggestionAccepted(item.text, root.tokenStart, root.tokenLength)
    }

    function categoryColor(cat) {
        if (cat === "operator" || cat === "logical") return Theme.accentAmber
        if (cat === "function") return Theme.accentPurple
        if (cat === "protocol") return Theme.accentCyan
        return Theme.accentGreen
    }

    Box {
        id: popupBox
        anchors.fill: parent
        active: true
        color: Theme.bg
        heading: "Suggestions"
        headingColor: Theme.accentCyan
        badge: root.suggestions.length > 0 ? ("[" + root.suggestions.length + " matches]") : ""
        badgeColor: Theme.accentGreen
        trailingTitle: "[Tab] Complete  [↑↓] Select  [Esc] Close"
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
                if (root.selectedIndex !== currentIndex) root.selectedIndex = currentIndex
            }

            delegate: Item {
                id: itemDelegate
                required property int index
                required property var modelData

                width: Math.max(1, suggestionList.width - suggestionList.rightPadding)
                height: 1

                readonly property bool isSelected: itemDelegate.index === root.selectedIndex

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
                        Qt.callLater(root.acceptIndex, itemDelegate.index)
                    }
                }
            }
        }
    }
}
