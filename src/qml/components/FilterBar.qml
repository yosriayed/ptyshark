// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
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

    readonly property color accentColor: {
        if (root.isFilterActive) {
            if (root.suggestionModel.syntaxEmpty) {
                return Theme.borderFocus;
            }
            return root.suggestionModel.syntaxValid ? Theme.accentGreen : Theme.accentRed;
        }
        if (root.appliedFilter.length > 0) {
            return Theme.accentCyan;
        }
        return Theme.divLine;
    }

    readonly property string validationBadge: {
        if (!root.isFilterActive) {
            return root.appliedFilter.length > 0 ? qsTr("● Active") : "";
        }
        if (root.suggestionModel.syntaxEmpty) {
            return "";
        }
        return root.suggestionModel.syntaxValid ? qsTr("[✓ Valid]") : qsTr("[✗ Invalid]");
    }

    readonly property color validationBadgeColor: {
        if (!root.isFilterActive) {
            return Theme.accentCyan;
        }
        return root.suggestionModel.syntaxValid ? Theme.accentGreen : Theme.accentRed;
    }

    readonly property string trailingHint: {
        if (!root.isFilterActive) {
            return root.appliedFilter.length > 0 ? qsTr("[C] Clear  [/] Edit") : qsTr("[/] Filter");
        }
        if (!root.suggestionModel.syntaxEmpty && !root.suggestionModel.syntaxValid && root.suggestionModel.syntaxError.length > 0) {
            let err = root.suggestionModel.syntaxError;
            if (err.length > 32) {
                err = err.substring(0, 29) + "...";
            }
            return err;
        }
        return "";
    }

    readonly property color trailingHintColor: {
        if (!root.isFilterActive) {
            return Theme.textDim;
        }
        if (!root.suggestionModel.syntaxEmpty && !root.suggestionModel.syntaxValid) {
            return Theme.accentRed;
        }
        return Theme.textDim;
    }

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
        if (root.updateQueued || debounceTimer.running) {
            root.updateSuggestions(false);
        }
        debounceTimer.stop();
        root.updateQueued = false;
        if (root.suggestionsPopup) {
            root.suggestionsPopup.dismiss();
        }
        root.filterAccepted(filterInput.text);
    }

    function acceptCurrentSuggestion(): void {
        if (root.updateQueued || debounceTimer.running) {
            root.updateSuggestions(root.pendingForceOpen);
        }
        debounceTimer.stop();
        root.updateQueued = false;
        if (root.suggestionsPopup && root.suggestionsPopup.visible) {
            root.suggestionsPopup.acceptCurrent();
        }
    }

    function flushPendingSuggestions(forceOpen: bool): void {
        if (root.updateQueued || debounceTimer.running) {
            root.updateSuggestions(forceOpen || root.pendingForceOpen);
        } else if (forceOpen && root.suggestionsPopup && !root.suggestionsPopup.popupOpen) {
            root.updateSuggestions(true);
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

    implicitHeight: 1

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

    Rectangle {
        anchors.fill: parent
        color: Theme.barBg
    }

    Text {
        anchors {
            left: parent.left
            top: parent.top
        }
        visible: root.isFilterActive || root.appliedFilter.length > 0
        text: "▌"
        textFormat: Text.PlainText
        color: root.accentColor
    }

    RowLayout {
        anchors {
            fill: parent
            leftMargin: 1
            rightMargin: 1
        }
        spacing: 1

        Text {
            Layout.minimumWidth: implicitWidth
            text: "/"
            textFormat: Text.PlainText
            color: (root.isFilterActive || root.appliedFilter.length > 0) ? root.accentColor : Theme.textDim
            bold: true
        }

        // 1. Active input mode
        TextInput {
            id: filterInput
            objectName: "filter"
            visible: root.isFilterActive
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            Layout.minimumWidth: 10
            Layout.preferredHeight: 1
            color: Theme.title
            cursorVisible: true
            placeholderText: qsTr("Apply a display filter… (e.g. ip.addr == 1.2.3.4)")

            onActiveFocusChanged: {
                if (!filterInput.activeFocus && root.isFilterActive) {
                    Qt.callLater(() => {
                        if (!filterInput.activeFocus && root.isFilterActive) {
                            root.closeFilter();
                        }
                    });
                }
            }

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

                if (event.key === Qt.Key_Tab && !ctrl && !alt) {
                    root.flushPendingSuggestions(true);
                    if (root.suggestionsPopup && root.suggestionsPopup.visible) {
                        root.suggestionsPopup.acceptCurrent();
                    }
                    event.accepted = true;
                    return;
                }

                if ((event.key === Qt.Key_Up || event.key === Qt.Key_Down || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && (root.updateQueued || debounceTimer.running)) {
                    root.updateSuggestions(root.pendingForceOpen);
                }

                const popupOpen = Boolean(root.suggestionsPopup && root.suggestionsPopup.visible);
                const userNavigatingPopup = popupOpen && Boolean(root.suggestionsPopup && root.suggestionsPopup.userNavigated);

                // History recall on Up/Down when suggestions popup is closed OR input is empty (unless actively navigating suggestions)
                if ((event.key === Qt.Key_Up || event.key === Qt.Key_Down) && (!popupOpen || root.historyIndex >= 0 || (filterInput.text.length === 0 && !userNavigatingPopup))) {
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

        // 2. Inactive mode with applied filter
        Text {
            visible: !root.isFilterActive && root.appliedFilter.length > 0
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            clip: true
            text: root.appliedFilter
            textFormat: Text.PlainText
            color: Theme.title
            bold: true
        }

        // 3. Inactive mode without filter
        Text {
            visible: !root.isFilterActive && root.appliedFilter.length === 0
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            clip: true
            text: qsTr("No display filter applied.")
            textFormat: Text.PlainText
            color: Theme.textDim
        }

        Text {
            visible: root.validationBadge.length > 0
            Layout.minimumWidth: visible ? implicitWidth : 0
            text: root.validationBadge
            textFormat: Text.PlainText
            color: root.validationBadgeColor
            bold: true
        }

        Text {
            visible: root.trailingHint.length > 0 && (!root.isFilterActive || root.width >= 96)
            Layout.minimumWidth: visible ? implicitWidth : 0
            text: root.trailingHint
            textFormat: Text.PlainText
            color: root.trailingHintColor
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
