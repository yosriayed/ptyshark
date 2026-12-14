// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Box {
    id: root

    required property FilterSuggestionModel suggestionModel
    required property string appliedFilter
    property list<string> filterHistory: []
    property bool isFilterActive: false
    property alias filterInputItem: filterInput
    property FilterSuggestionsPopup suggestionsPopup: null
    property bool pendingForceOpen: false
    property bool updateQueued: false
    property int historyIndex: -1
    property string historyDraft: ""
    property bool navigatingHistory: false

    signal filterAccepted(string filterText)
    signal filterCancelled

    function openFilter(): void {
        root.isFilterActive = true;
        root.historyIndex = -1;
        root.historyDraft = root.appliedFilter;
        filterInput.text = root.appliedFilter;
        filterInput.focus = true;
        filterInput.selectAll();
        root.updateSuggestions(true);
    }

    function openFilterWithText(expression: string): void {
        root.isFilterActive = true;
        root.historyIndex = -1;
        root.historyDraft = expression;
        filterInput.text = expression;
        filterInput.focus = true;
        filterInput.cursorPosition = expression.length;
        root.updateSuggestions(false);
    }

    function browseHistory(delta: int): bool {
        const hist = root.filterHistory;
        if (!hist || hist.length === 0) {
            return false;
        }
        let nextIdx = root.historyIndex;
        if (delta > 0) {
            if (nextIdx === -1) {
                root.historyDraft = filterInput.text;
                nextIdx = 0;
            } else if (nextIdx < hist.length - 1) {
                nextIdx++;
            } else {
                return true;
            }
        } else {
            if (nextIdx === -1) {
                return false;
            }
            nextIdx--;
        }
        root.historyIndex = nextIdx;
        root.navigatingHistory = true;
        if (root.suggestionsPopup) {
            root.suggestionsPopup.dismiss();
        }
        const nextText = String((nextIdx >= 0 && nextIdx < hist.length) ? hist[nextIdx] : root.historyDraft);
        filterInput.text = nextText;
        filterInput.cursorPosition = nextText.length;
        root.navigatingHistory = false;
        root.updateSuggestions(false);
        return true;
    }

    function closeFilter(): void {
        debounceTimer.stop();
        root.updateQueued = false;
        if (root.suggestionsPopup) {
            root.suggestionsPopup.dismiss();
        }
        root.isFilterActive = false;
        filterInput.focus = false;
        filterInput.text = root.appliedFilter;
    }

    function applyCurrentFilter(): void {
        debounceTimer.stop();
        root.updateQueued = false;
        if (root.suggestionsPopup) {
            root.suggestionsPopup.dismiss();
        }
        root.isFilterActive = false;
        root.filterAccepted(filterInput.text);
    }

    function acceptCurrentSuggestion(): void {
        debounceTimer.stop();
        root.updateQueued = false;
        if (root.suggestionsPopup && root.suggestionsPopup.visible) {
            root.suggestionsPopup.acceptCurrent();
        }
    }

    function queueCoalescedUpdate(forceOpen: bool): void {
        if (forceOpen) {
            root.pendingForceOpen = true;
        }
        if (!root.updateQueued) {
            root.updateQueued = true;
            Qt.callLater(root.flushQueuedUpdate);
        }
    }

    function flushQueuedUpdate(): void {
        if (!root.updateQueued) {
            return;
        }
        root.updateQueued = false;
        if (root.isFilterActive) {
            root.updateSuggestions(root.pendingForceOpen);
        }
    }

    function updateSuggestions(forceOpen: bool): void {
        if (!root.isFilterActive) {
            return;
        }
        debounceTimer.stop();
        root.updateQueued = false;
        root.pendingForceOpen = false;
        root.suggestionModel.update(filterInput.text, filterInput.cursorPosition);
        if (root.suggestionsPopup) {
            root.suggestionsPopup.syncAfterModelUpdate(forceOpen);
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
        if (root.suggestionModel.syntaxEmpty) {
            return Theme.borderFocus;
        }
        return root.suggestionModel.syntaxValid ? Theme.accentGreen : Theme.accentRed;
    }
    heading: qsTr("Display Filter")
    headingColor: {
        if (!root.isFilterActive) {
            return Theme.title;
        }
        if (root.suggestionModel.syntaxEmpty) {
            return Theme.accentCyan;
        }
        return root.suggestionModel.syntaxValid ? Theme.accentGreen : Theme.accentRed;
    }
    badge: {
        if (!root.isFilterActive) {
            return root.appliedFilter.length > 0 ? qsTr("[● Active]") : "";
        }
        if (root.suggestionModel.syntaxEmpty) {
            return "";
        }
        return root.suggestionModel.syntaxValid ? qsTr("[✓ Valid]") : qsTr("[✗ Invalid]");
    }
    badgeColor: {
        if (!root.isFilterActive) {
            return Theme.accentCyan;
        }
        return root.suggestionModel.syntaxValid ? Theme.accentGreen : Theme.accentRed;
    }
    trailingTitle: {
        if (!root.isFilterActive) {
            if (root.appliedFilter.length > 0) {
                return qsTr("[C] Clear  [/] Edit");
            }
            return qsTr("[/] Filter");
        }
        if (!root.suggestionModel.syntaxEmpty && !root.suggestionModel.syntaxValid && root.suggestionModel.syntaxError.length > 0) {
            let err = root.suggestionModel.syntaxError;
            if (err.length > 36) {
                err = err.substring(0, 33) + "...";
            }
            return "[✗ " + err + "]";
        }
        return "";
    }
    trailingTitleColor: {
        if (!root.isFilterActive) {
            return Theme.textDim;
        }
        if (!root.suggestionModel.syntaxEmpty && !root.suggestionModel.syntaxValid) {
            return Theme.accentRed;
        }
        if (!root.suggestionModel.syntaxEmpty && root.suggestionModel.syntaxValid) {
            return Theme.accentGreen;
        }
        return Theme.accentAmber;
    }

    onAppliedFilterChanged: {
        if (!root.isFilterActive) {
            filterInput.text = root.appliedFilter;
        }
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
        filterInput.text = root.appliedFilter;
    }

    Timer {
        id: debounceTimer
        interval: 75
        repeat: false
        onTriggered: {
            if (root.isFilterActive) {
                root.updateSuggestions(root.pendingForceOpen);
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
                if (root.isFilterActive && !root.navigatingHistory) {
                    root.historyIndex = -1;
                    if (root.suggestionsPopup && root.suggestionsPopup.popupOpen) {
                        root.queueCoalescedUpdate(true);
                    } else {
                        root.pendingForceOpen = true;
                        debounceTimer.restart();
                    }
                }
            }

            onCursorPositionChanged: {
                if (root.isFilterActive && root.suggestionsPopup && root.suggestionsPopup.popupOpen) {
                    root.queueCoalescedUpdate(false);
                }
            }

            Keys.onPressed: event => {
                const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
                const alt = (event.modifiers & Qt.AltModifier) !== 0;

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

                // Unconditional filter history recall: Ctrl+P / Ctrl+N or Alt+Up / Alt+Down
                if ((event.key === Qt.Key_P && ctrl) || (event.key === Qt.Key_Up && alt)) {
                    debounceTimer.stop();
                    root.browseHistory(1);
                    event.accepted = true;
                    return;
                }
                if ((event.key === Qt.Key_N && ctrl) || (event.key === Qt.Key_Down && alt)) {
                    debounceTimer.stop();
                    root.browseHistory(-1);
                    event.accepted = true;
                    return;
                }

                const popupOpen = Boolean(root.suggestionsPopup && root.suggestionsPopup.visible);

                // History recall on Up/Down when suggestions popup is closed OR input is empty (or already browsing history)
                if ((event.key === Qt.Key_Up || event.key === Qt.Key_Down) && (!popupOpen || filterInput.text.length === 0 || root.historyIndex >= 0)) {
                    if (root.filterHistory.length > 0 && (event.key === Qt.Key_Up || root.historyIndex >= 0)) {
                        debounceTimer.stop();
                        if (root.browseHistory(event.key === Qt.Key_Up ? 1 : -1)) {
                            event.accepted = true;
                            return;
                        }
                    }
                }

                if (popupOpen) {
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
        visible: !root.isFilterActive && root.appliedFilter.length > 0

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
            text: root.appliedFilter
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
        visible: !root.isFilterActive && root.appliedFilter.length === 0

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
