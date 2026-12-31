// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

ModalDialog {
    id: root

    required property CaptureSession session
    required property FileBrowserModel fileBrowser
    required property SettingsStore settings

    property int openTab: 0 // 0 = Browse, 1 = Recent Files
    property int selectedIndex: 0
    property int recentSelectedIndex: 0
    property string errorText: ""

    readonly property bool showingRecent: root.openTab === 1

    signal fileOpened(string path)
    signal cancelled

    function openForLoad(): void {
        root.openTab = 0;
        root.errorText = "";
        root.selectedIndex = 0;
        root.recentSelectedIndex = 0;
        root.fileBrowser.refresh();
        pathInput.text = "";
        root.open();
        pathInput.focus = true;
    }

    function cancelDialog(): void {
        root.errorText = "";
        root.close();
        root.cancelled();
    }

    function toggleOpenTab(): void {
        root.openTab = (root.openTab === 0) ? 1 : 0;
        root.errorText = "";
        if (root.showingRecent) {
            root.recentSelectedIndex = Math.min(root.recentSelectedIndex, Math.max(0, root.settings.recentFiles.length - 1));
            root.forceActiveFocus();
        } else {
            pathInput.focus = true;
        }
    }

    function selectPrevious(): void {
        if (root.showingRecent) {
            if (root.recentSelectedIndex > 0) {
                root.recentSelectedIndex--;
            }
        } else if (root.selectedIndex > 0) {
            root.selectedIndex--;
        }
    }

    function selectNext(): void {
        if (root.showingRecent) {
            if (root.recentSelectedIndex < root.settings.recentFiles.length - 1) {
                root.recentSelectedIndex++;
            }
        } else if (root.selectedIndex < root.fileBrowser.count - 1) {
            root.selectedIndex++;
        }
    }

    function pageMove(delta: int): void {
        if (root.showingRecent) {
            const count = root.settings.recentFiles.length;
            if (count > 0) {
                root.recentSelectedIndex = Math.max(0, Math.min(count - 1, root.recentSelectedIndex + delta));
            }
        } else {
            const count = root.fileBrowser.count;
            if (count > 0) {
                root.selectedIndex = Math.max(0, Math.min(count - 1, root.selectedIndex + delta));
            }
        }
    }

    function openTargetFile(targetPath: string): void {
        if (!root.fileBrowser.fileExists(targetPath)) {
            root.errorText = qsTr("File not found: %1").arg(targetPath);
            return;
        }
        root.errorText = "";
        root.close();
        if (root.session.open(targetPath)) {
            root.fileOpened(targetPath);
        } else {
            root.cancelled();
        }
    }

    function openSelectedRecent(): void {
        const recents = root.settings.recentFiles;
        if (recents.length === 0 || root.recentSelectedIndex < 0 || root.recentSelectedIndex >= recents.length) {
            return;
        }
        root.openTargetFile(recents[root.recentSelectedIndex]);
    }

    function activateBrowseRow(row: int): void {
        if (row < 0 || row >= root.fileBrowser.count) {
            return;
        }
        const idx = root.fileBrowser.index(row, 0);
        const isDir = root.fileBrowser.data(idx, FileBrowserModel.Role.IsDir);
        const fullPath = String(root.fileBrowser.data(idx, FileBrowserModel.Role.FullPath));
        if (isDir) {
            if (root.fileBrowser.navigateTo(fullPath)) {
                root.selectedIndex = 0;
                pathInput.text = "";
                root.errorText = "";
            }
            return;
        }
        root.openTargetFile(fullPath);
    }

    function submitOpen(): void {
        if (root.showingRecent) {
            root.openSelectedRecent();
            return;
        }
        const raw = pathInput.text.trim();
        if (raw.length === 0) {
            root.activateBrowseRow(root.selectedIndex);
            return;
        }
        const resolved = root.fileBrowser.resolvePath(raw);
        if (root.fileBrowser.isDirectory(resolved)) {
            if (root.fileBrowser.navigateTo(resolved)) {
                root.selectedIndex = 0;
                pathInput.text = "";
                root.errorText = "";
            }
            return;
        }
        root.openTargetFile(resolved);
    }

    function handleNavigationKey(event: KeyEvent): bool {
        if (event.key === Qt.Key_Escape) {
            root.cancelDialog();
            return true;
        }
        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
            root.toggleOpenTab();
            return true;
        }
        if (event.key === Qt.Key_Up) {
            root.selectPrevious();
            return true;
        }
        if (event.key === Qt.Key_Down) {
            root.selectNext();
            return true;
        }
        if (event.key === Qt.Key_PageUp) {
            root.pageMove(-fileLists.pageStep);
            return true;
        }
        if (event.key === Qt.Key_PageDown) {
            root.pageMove(fileLists.pageStep);
            return true;
        }
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.submitOpen();
            return true;
        }
        return false;
    }

    preferredWidth: 96
    minWidth: 40
    preferredHeight: 26
    minHeight: 14
    closePolicy: Popup.CloseOnOutsideClick
    initialFocusItem: pathInput

    onRejected: {
        root.errorText = "";
        root.cancelled();
    }

    Keys.onPressed: event => {
        if (!root.handleNavigationKey(event)) {
            if (event.key === Qt.Key_Backspace && !pathInput.activeFocus && !root.showingRecent) {
                if (root.fileBrowser.goUp()) {
                    root.selectedIndex = 0;
                }
            }
        }
        event.accepted = true;
    }

    titleContent: RowLayout {
        anchors.fill: parent
        spacing: 2

        Row {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            spacing: 2
            clip: true

            Text {
                text: qsTr("Open Capture File")
                textFormat: Text.PlainText
                color: Theme.title
                bold: true
            }

            Row {
                spacing: 1

                SelectablePill {
                    text: qsTr("Browse")
                    selected: !root.showingRecent
                    onClicked: {
                        if (root.showingRecent) {
                            root.toggleOpenTab();
                        }
                    }
                }

                SelectablePill {
                    text: qsTr("Recent (%1)").arg(root.settings.recentFiles.length)
                    selected: root.showingRecent
                    onClicked: {
                        if (!root.showingRecent) {
                            root.toggleOpenTab();
                        }
                    }
                }
            }
        }

        ActionPill {
            keyText: qsTr("[Tab]")
            labelText: root.showingRecent ? qsTr("Browse") : qsTr("Recent")
            onActivated: root.toggleOpenTab()
        }

        ActionPill {
            keyText: qsTr("[Esc]")
            labelText: qsTr("Cancel")
            onActivated: root.cancelDialog()
        }
    }

    footerContent: RowLayout {
        anchors.fill: parent
        spacing: 2

        ActionPill {
            Layout.minimumWidth: implicitWidth
            Layout.preferredHeight: 1
            keyText: qsTr("[Enter]")
            labelText: qsTr("Open")
            onActivated: root.submitOpen()
        }

        Text {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            horizontalAlignment: text.length > width ? Qt.AlignLeft : Qt.AlignRight
            clip: true
            text: {
                if (root.errorText.length > 0) {
                    return root.errorText;
                }
                if (root.fileBrowser.errorMessage.length > 0) {
                    return root.fileBrowser.errorMessage;
                }
                if (root.showingRecent) {
                    const n = root.settings.recentFiles.length;
                    return n === 1 ? qsTr("1 recent file") : qsTr("%1 recent files").arg(n);
                }
                return qsTr("%1 items").arg(root.fileBrowser.count);
            }
            textFormat: Text.PlainText
            color: (root.errorText.length > 0 || root.fileBrowser.errorMessage.length > 0) ? Theme.accentRed : Theme.textDim
            bold: root.errorText.length > 0
        }
    }

    // Current directory strip (hidden on Recent tab)
    Item {
        id: dirStrip
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
        }
        height: visible ? 1 : 0
        visible: !root.showingRecent

        Rectangle {
            anchors.fill: parent
            color: Theme.barBg
        }

        RowLayout {
            anchors {
                fill: parent
                leftMargin: 2
                rightMargin: 2
            }
            spacing: 1

            Text {
                Layout.minimumWidth: implicitWidth
                text: qsTr("Dir:")
                textFormat: Text.PlainText
                color: Theme.accentCyan
                bold: true
            }

            Text {
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                clip: true
                text: root.fileBrowser.currentDir
                textFormat: Text.PlainText
                color: Theme.textSecondary
            }

            ActionPill {
                visible: root.fileBrowser.canGoUp
                keyText: "[..]"
                labelText: qsTr("Up")
                onActivated: {
                    if (root.fileBrowser.goUp()) {
                        root.selectedIndex = 0;
                    }
                }
            }
        }
    }

    HorizontalRule {
        id: listTopDivider
        anchors {
            left: parent.left
            right: parent.right
            top: dirStrip.bottom
        }
        visible: !root.showingRecent
    }

    // Path input row (hidden on Recent tab)
    Item {
        id: inputRow
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        height: visible ? 1 : 0
        visible: !root.showingRecent

        Rectangle {
            anchors.fill: parent
            color: Theme.barBg
        }

        RowLayout {
            anchors {
                fill: parent
                leftMargin: 2
                rightMargin: 2
            }
            spacing: 1

            Text {
                Layout.minimumWidth: implicitWidth
                text: qsTr("Path:")
                textFormat: Text.PlainText
                color: Theme.accentAmber
                bold: true
            }

            TextInput {
                id: pathInput
                objectName: "fileDialogInput"
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.minimumWidth: 10
                Layout.preferredHeight: 1
                color: Theme.title
                cursorVisible: true
                placeholderText: qsTr("Type path or press Enter on highlighted file")

                Keys.onPressed: event => {
                    if (root.handleNavigationKey(event)) {
                        event.accepted = true;
                    }
                }
            }
        }
    }

    HorizontalRule {
        id: inputDivider
        anchors {
            left: parent.left
            right: parent.right
            bottom: inputRow.top
        }
        visible: !root.showingRecent && !Theme.hasSurfaceChrome
    }

    FileDialogLists {
        id: fileLists
        anchors {
            left: parent.left
            right: parent.right
            top: root.showingRecent ? parent.top : listTopDivider.bottom
            topMargin: root.showingRecent ? 1 : 0
            bottom: root.showingRecent ? parent.bottom : inputDivider.top
            bottomMargin: (root.showingRecent && !Theme.hasSurfaceChrome) ? 1 : 0
        }
        fileBrowser: root.fileBrowser
        settings: root.settings
        popupVisible: root.visible
        showingRecent: root.showingRecent
        selectedIndex: root.selectedIndex
        recentSelectedIndex: root.recentSelectedIndex
        onBrowseRowActivated: row => {
            root.selectedIndex = row;
            root.activateBrowseRow(row);
        }
        onRecentRowActivated: row => {
            root.recentSelectedIndex = row;
            root.openSelectedRecent();
        }
    }
}
