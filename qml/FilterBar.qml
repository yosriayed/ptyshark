// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Box {
    id: root

    required property CaptureController controller
    property bool isFilterActive: false
    property alias filterInputItem: filterInput
    property FilterSuggestionsPopup suggestionsPopup: null

    property bool syntaxValid: true
    property string syntaxError: ""
    property bool syntaxEmpty: true

    signal filterAccepted(string filterText)
    signal filterCancelled

    function openFilter(): void {
        root.isFilterActive = true;
        filterInput.text = root.controller.filter;
        filterInput.focus = true;
        filterInput.selectAll();
        root.updateSuggestions(true);
    }

    function closeFilter(): void {
        debounceTimer.stop();
        if (root.suggestionsPopup) {
            root.suggestionsPopup.dismiss();
        }
        root.isFilterActive = false;
        filterInput.focus = false;
        filterInput.text = root.controller.filter;
    }

    function applyCurrentFilter(): void {
        debounceTimer.stop();
        if (root.suggestionsPopup) {
            root.suggestionsPopup.dismiss();
        }
        root.isFilterActive = false;
        root.filterAccepted(filterInput.text);
    }

    function updateSuggestions(forceOpen: bool): void {
        if (!root.isFilterActive || !root.controller) {
            return;
        }
        const res = root.controller.filterSuggestions(filterInput.text, filterInput.cursorPosition);
        root.syntaxValid = res.syntaxValid;
        root.syntaxError = res.syntaxError || "";
        root.syntaxEmpty = res.syntaxEmpty;
        if (root.suggestionsPopup) {
            root.suggestionsPopup.setSuggestions(res.suggestions, res.tokenStart, res.tokenLength, forceOpen);
        }
    }

    function applySuggestion(suggestionText: string, tStart: int, tLen: int): void {
        const currentText = filterInput.text;
        const before = currentText.slice(0, tStart);
        const after = currentText.slice(tStart + tLen);
        let insert = suggestionText;
        let cursorOffset = 0;
        if (insert.endsWith("()")) {
            cursorOffset = -1;
        } else if (!insert.endsWith(".") && !after.startsWith(" ")) {
            insert += " ";
        }
        const newText = before + insert + after;
        filterInput.text = newText;
        const newCursor = (before + insert).length + cursorOffset;
        filterInput.cursorPosition = Math.max(0, Math.min(newText.length, newCursor));
        filterInput.focus = true;
        root.updateSuggestions(true);
    }

    implicitHeight: 3

    borderColor: {
        if (!root.isFilterActive) {
            return Theme.border;
        }
        if (root.syntaxEmpty) {
            return Theme.borderFocus;
        }
        return root.syntaxValid ? Theme.accentGreen : Theme.accentRed;
    }
    heading: qsTr("Display Filter")
    headingColor: {
        if (!root.isFilterActive) {
            return Theme.title;
        }
        if (root.syntaxEmpty) {
            return Theme.accentCyan;
        }
        return root.syntaxValid ? Theme.accentGreen : Theme.accentRed;
    }
    badge: {
        if (!root.isFilterActive) {
            return root.controller.filter.length > 0 ? qsTr("[● Active]") : "";
        }
        if (root.syntaxEmpty) {
            return "";
        }
        return root.syntaxValid ? qsTr("[✓ Valid]") : qsTr("[✗ Invalid]");
    }
    badgeColor: {
        if (!root.isFilterActive) {
            return Theme.accentCyan;
        }
        return root.syntaxValid ? Theme.accentGreen : Theme.accentRed;
    }
    trailingTitle: {
        if (!root.isFilterActive) {
            if (root.controller.filter.length > 0) {
                return qsTr("[C] Clear  [/] Edit");
            }
            return qsTr("[/] Filter");
        }
        if (!root.syntaxEmpty && !root.syntaxValid && root.syntaxError.length > 0) {
            let err = root.syntaxError;
            if (err.length > 36) {
                err = err.substring(0, 33) + "...";
            }
            return "[✗ " + err + "]";
        }
        if (root.suggestionsPopup && root.suggestionsPopup.visible && root.suggestionsPopup.suggestions.length > 0) {
            return qsTr("[Tab] Complete  [↑↓] Select  [Enter] Apply");
        }
        return qsTr("[Enter] Apply  [Esc] Cancel");
    }
    trailingTitleColor: {
        if (!root.isFilterActive) {
            return Theme.textDim;
        }
        if (!root.syntaxEmpty && !root.syntaxValid) {
            return Theme.accentRed;
        }
        if (!root.syntaxEmpty && root.syntaxValid) {
            return Theme.accentGreen;
        }
        return Theme.accentAmber;
    }

    onIsFilterActiveChanged: {
        if (!root.isFilterActive) {
            debounceTimer.stop();
            if (root.suggestionsPopup) {
                root.suggestionsPopup.dismiss();
            }
        }
    }

    Component.onCompleted: {
        filterInput.text = root.controller.filter;
    }

    Timer {
        id: debounceTimer
        interval: 75
        repeat: false
        onTriggered: {
            if (root.isFilterActive) {
                root.updateSuggestions(true);
            }
        }
    }

    Connections {
        target: root.controller
        function onFilterChanged(): void {
            if (!root.isFilterActive) {
                filterInput.text = root.controller.filter;
            }
        }
    }

    // 1. Active input mode: ONLY displayed when actively editing
    RowLayout {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            leftMargin: 1
            rightMargin: 1
        }
        height: 1
        spacing: 1
        visible: root.isFilterActive

        Text {
            Layout.minimumWidth: implicitWidth
            text: qsTr("dfilter:")
            textFormat: Text.PlainText
            color: Theme.accentCyan
            bold: true
        }

        TextInput {
            id: filterInput
            objectName: "filter"
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            Layout.minimumWidth: 10
            Layout.preferredHeight: 1
            color: Theme.title
            cursorVisible: true
            placeholderText: qsTr("Apply a display filter ... (e.g. ip.addr == 1.2.3.4)")

            onTextChanged: {
                if (root.isFilterActive) {
                    debounceTimer.restart();
                }
            }

            onCursorPositionChanged: {
                if (root.isFilterActive && root.suggestionsPopup && root.suggestionsPopup.popupOpen) {
                    root.updateSuggestions(false);
                }
            }

            Keys.onPressed: event => {
                if (event.key === Qt.Key_Escape) {
                    debounceTimer.stop();
                    if (root.suggestionsPopup && root.suggestionsPopup.visible) {
                        root.suggestionsPopup.dismiss();
                        event.accepted = true;
                        return;
                    }
                    root.closeFilter();
                    root.filterCancelled();
                    event.accepted = true;
                    return;
                }

                if (root.suggestionsPopup && root.suggestionsPopup.visible) {
                    if (event.key === Qt.Key_Down) {
                        root.suggestionsPopup.selectNext();
                        event.accepted = true;
                        return;
                    }
                    if (event.key === Qt.Key_Up) {
                        root.suggestionsPopup.selectPrevious();
                        event.accepted = true;
                        return;
                    }
                    if (event.key === Qt.Key_Tab) {
                        debounceTimer.stop();
                        root.suggestionsPopup.acceptCurrent();
                        event.accepted = true;
                        return;
                    }
                    if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && root.suggestionsPopup.userNavigated) {
                        debounceTimer.stop();
                        root.suggestionsPopup.acceptCurrent();
                        event.accepted = true;
                        return;
                    }
                }

                if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    root.applyCurrentFilter();
                    event.accepted = true;
                    return;
                }

                if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                    event.accepted = true;
                    return;
                }
            }
        }
    }

    // 2. Inactive mode with applied filter: shows active expression (not input)
    RowLayout {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            leftMargin: 1
            rightMargin: 1
        }
        height: 1
        spacing: 1
        visible: !root.isFilterActive && root.controller.filter.length > 0

        Text {
            Layout.minimumWidth: implicitWidth
            text: qsTr("Filter:")
            textFormat: Text.PlainText
            color: Theme.accentCyan
            bold: true
        }

        Text {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            clip: true
            text: root.controller.filter
            textFormat: Text.PlainText
            color: Theme.title
            bold: true
        }
    }

    // 3. Inactive mode without filter: clean hint (not an active input)
    Row {
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            leftMargin: 1
            rightMargin: 1
        }
        clip: true
        spacing: 1
        visible: !root.isFilterActive && root.controller.filter.length === 0

        Text {
            text: qsTr("No display filter applied.")
            textFormat: Text.PlainText
            color: Theme.textDim
        }
    }

    MouseArea {
        anchors.fill: parent
        visible: !root.isFilterActive
        onClicked: {
            root.openFilter();
        }
    }
}
