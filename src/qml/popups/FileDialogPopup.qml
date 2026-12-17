// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Popup {
    id: root

    required property CaptureSession session
    required property FileBrowserModel fileBrowser
    required property SettingsStore settings

    property int dialogMode: Ptyshark.FileDialogMode.Open
    property int openTab: 0 // 0 = Browse, 1 = Recent Files
    property int saveScope: Ptyshark.SaveScope.AllPackets
    property int selectedIndex: 0
    property int recentSelectedIndex: 0
    property bool overwritePending: false
    property string pendingOverwritePath: ""
    property string errorText: ""

    readonly property bool isSaveMode: root.dialogMode === Ptyshark.FileDialogMode.Save
    readonly property bool showingRecent: !root.isSaveMode && root.openTab === 1

    signal fileOpened(string path)
    signal fileSaved(string path)
    signal cancelled

    function openForLoad(): void {
        root.dialogMode = Ptyshark.FileDialogMode.Open;
        root.openTab = 0;
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        root.selectedIndex = 0;
        root.recentSelectedIndex = 0;
        root.fileBrowser.refresh();
        pathInput.text = "";
        root.open();
        pathInput.focus = true;
    }

    function openForSave(): void {
        root.dialogMode = Ptyshark.FileDialogMode.Save;
        root.openTab = 0;
        root.saveScope = Ptyshark.SaveScope.AllPackets;
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        root.selectedIndex = 0;
        root.fileBrowser.refresh();
        const isLive = root.session.liveCapture.captureInterface.length > 0;
        pathInput.text = root.fileBrowser.defaultSaveFilename(root.session.filename, isLive);
        root.open();
        pathInput.focus = true;
        pathInput.selectAll();
    }

    function cancelDialog(): void {
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        root.close();
        root.cancelled();
    }

    function toggleSaveScope(): void {
        if (!root.isSaveMode) {
            return;
        }
        root.saveScope = (root.saveScope === Ptyshark.SaveScope.AllPackets) ? Ptyshark.SaveScope.DisplayedPackets : Ptyshark.SaveScope.AllPackets;
        root.overwritePending = false;
        root.errorText = "";
    }

    function toggleOpenTab(): void {
        if (root.isSaveMode) {
            return;
        }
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

    function openSelectedRecent(): void {
        const recents = root.settings.recentFiles;
        if (recents.length === 0 || root.recentSelectedIndex < 0 || root.recentSelectedIndex >= recents.length) {
            return;
        }
        const target = recents[root.recentSelectedIndex];
        if (!root.fileBrowser.fileExists(target)) {
            root.errorText = qsTr("File not found: %1").arg(target);
            return;
        }
        if (root.session.open(target)) {
            root.close();
            root.fileOpened(target);
        } else {
            root.errorText = root.session.status;
        }
    }

    function activateBrowseRow(row: int): void {
        if (row < 0 || row >= root.fileBrowser.count) {
            return;
        }
        const idx = root.fileBrowser.index(row, 0);
        const isDir = root.fileBrowser.data(idx, FileBrowserModel.Role.IsDir);
        const fullPath = String(root.fileBrowser.data(idx, FileBrowserModel.Role.FullPath));
        const name = String(root.fileBrowser.data(idx, FileBrowserModel.Role.Name));
        if (isDir) {
            if (root.fileBrowser.navigateTo(fullPath)) {
                root.selectedIndex = 0;
                if (!root.isSaveMode) {
                    pathInput.text = "";
                }
                root.errorText = "";
                root.overwritePending = false;
            }
            return;
        }
        if (root.isSaveMode) {
            pathInput.text = name;
            root.overwritePending = false;
            root.errorText = "";
            pathInput.focus = true;
        } else {
            if (root.session.open(fullPath)) {
                root.close();
                root.fileOpened(fullPath);
            } else {
                root.errorText = root.session.status;
            }
        }
    }

    function submitSave(allowOverwrite: bool): void {
        const raw = pathInput.text.trim();
        if (raw.length === 0) {
            root.errorText = qsTr("Enter a filename to save");
            return;
        }
        if (root.fileBrowser.isDirectory(raw)) {
            if (root.fileBrowser.navigateTo(raw)) {
                root.selectedIndex = 0;
                root.errorText = "";
                root.overwritePending = false;
            }
            return;
        }
        const res = root.session.saveCapture(raw, root.saveScope, allowOverwrite);
        if (res.ok) {
            root.overwritePending = false;
            root.pendingOverwritePath = "";
            root.errorText = "";
            const savedPath = String(res.path || raw);
            root.close();
            root.fileSaved(savedPath);
        } else if (res.exists) {
            root.overwritePending = true;
            root.pendingOverwritePath = root.fileBrowser.resolvePath(raw);
            root.errorText = "";
            root.forceActiveFocus();
        } else {
            root.overwritePending = false;
            root.errorText = String(res.error || qsTr("Failed to save capture"));
        }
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
        if (root.session.open(resolved)) {
            root.close();
            root.fileOpened(resolved);
        } else {
            root.errorText = root.session.status;
        }
    }

    anchors.centerIn: parent
    width: parent ? Math.max(1, Math.min(parent.width, Math.min(Math.max(40, parent.width - 4), 96))) : 84
    height: parent ? Math.max(1, Math.min(parent.height, Math.min(Math.max(14, parent.height - 4), 26))) : 22
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

    onRejected: {
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        root.cancelled();
    }

    Keys.onPressed: event => {
        const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;

        if (root.overwritePending) {
            if (event.key === Qt.Key_Y || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                root.submitSave(true);
            } else if (event.key === Qt.Key_N || event.key === Qt.Key_Escape) {
                root.overwritePending = false;
                root.pendingOverwritePath = "";
                pathInput.focus = true;
            }
            event.accepted = true;
            return;
        }

        if (event.key === Qt.Key_Escape) {
            root.cancelDialog();
        } else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
            if (!root.isSaveMode) {
                root.toggleOpenTab();
            } else {
                root.toggleSaveScope();
            }
        } else if (event.key === Qt.Key_D && ctrl && root.isSaveMode) {
            root.toggleSaveScope();
        } else if (event.key === Qt.Key_Up) {
            root.selectPrevious();
        } else if (event.key === Qt.Key_Down) {
            root.selectNext();
        } else if (event.key === Qt.Key_PageUp) {
            root.pageMove(-fileLists.pageStep);
        } else if (event.key === Qt.Key_PageDown) {
            root.pageMove(fileLists.pageStep);
        } else if (event.key === Qt.Key_Backspace && !pathInput.activeFocus && !root.showingRecent) {
            if (root.fileBrowser.goUp()) {
                root.selectedIndex = 0;
            }
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (root.isSaveMode) {
                root.submitSave(false);
            } else {
                root.submitOpen();
            }
        }
        event.accepted = true;
    }

    Rectangle {
        id: dialogFrame
        anchors.fill: parent
        color: Theme.bg
        border.style: Border.Single
        border.color: Theme.borderFocus

        Item {
            id: innerArea
            anchors.fill: parent

            // Title bar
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

                    Row {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        spacing: 2
                        clip: true

                        Text {
                            text: root.isSaveMode ? qsTr("Save / Export Capture") : qsTr("Open Capture File")
                            textFormat: Text.PlainText
                            color: Theme.title
                            bold: true
                        }

                        // Open mode tabs: Browse / Recent
                        Row {
                            visible: !root.isSaveMode
                            spacing: 1

                            Item {
                                implicitWidth: browseTabText.implicitWidth + 2
                                implicitHeight: 1
                                width: implicitWidth
                                height: 1

                                Rectangle {
                                    anchors.fill: parent
                                    color: !root.showingRecent ? Theme.selectedBg : "transparent"
                                }
                                Text {
                                    id: browseTabText
                                    anchors.centerIn: parent
                                    text: qsTr("Browse")
                                    textFormat: Text.PlainText
                                    color: !root.showingRecent ? Theme.selectedFg : Theme.textDim
                                    bold: !root.showingRecent
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        if (root.showingRecent) {
                                            root.toggleOpenTab();
                                        }
                                    }
                                }
                            }

                            Item {
                                implicitWidth: recentTabText.implicitWidth + 2
                                implicitHeight: 1
                                width: implicitWidth
                                height: 1

                                Rectangle {
                                    anchors.fill: parent
                                    color: root.showingRecent ? Theme.selectedBg : "transparent"
                                }
                                Text {
                                    id: recentTabText
                                    anchors.centerIn: parent
                                    text: qsTr("Recent (%1)").arg(root.settings.recentFiles.length)
                                    textFormat: Text.PlainText
                                    color: root.showingRecent ? Theme.selectedFg : Theme.textDim
                                    bold: root.showingRecent
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: {
                                        if (!root.showingRecent) {
                                            root.toggleOpenTab();
                                        }
                                    }
                                }
                            }
                        }
                    }

                    ActionPill {
                        visible: !root.isSaveMode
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
            }

            // Current directory strip (hidden on Recent tab)
            Item {
                id: dirStrip
                anchors {
                    left: parent.left
                    right: parent.right
                    top: titleBar.bottom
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

            // Save scope row (only in Save mode)
            Item {
                id: scopeStrip
                anchors {
                    left: parent.left
                    right: parent.right
                    top: dirStrip.bottom
                }
                height: visible ? 1 : 0
                visible: root.isSaveMode

                Rectangle {
                    anchors.fill: parent
                    color: Theme.barBg
                }

                Row {
                    anchors {
                        fill: parent
                        leftMargin: 2
                        rightMargin: 2
                    }
                    spacing: 2
                    clip: true

                    Text {
                        text: qsTr("Scope:")
                        textFormat: Text.PlainText
                        color: Theme.accentAmber
                        bold: true
                    }

                    Item {
                        implicitWidth: allScopeText.implicitWidth + 2
                        implicitHeight: 1
                        width: implicitWidth
                        height: 1

                        Rectangle {
                            anchors.fill: parent
                            color: root.saveScope === Ptyshark.SaveScope.AllPackets ? Theme.selectedBg : "transparent"
                        }
                        Text {
                            id: allScopeText
                            anchors.centerIn: parent
                            text: (root.saveScope === Ptyshark.SaveScope.AllPackets ? "● " : "○ ") + qsTr("All Packets (%1)").arg(root.session.totalCount)
                            textFormat: Text.PlainText
                            color: root.saveScope === Ptyshark.SaveScope.AllPackets ? Theme.selectedFg : Theme.textDim
                            bold: root.saveScope === Ptyshark.SaveScope.AllPackets
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                root.saveScope = Ptyshark.SaveScope.AllPackets;
                                root.overwritePending = false;
                            }
                        }
                    }

                    Item {
                        implicitWidth: dispScopeText.implicitWidth + 2
                        implicitHeight: 1
                        width: implicitWidth
                        height: 1

                        Rectangle {
                            anchors.fill: parent
                            color: root.saveScope === Ptyshark.SaveScope.DisplayedPackets ? Theme.selectedBg : "transparent"
                        }
                        Text {
                            id: dispScopeText
                            anchors.centerIn: parent
                            text: (root.saveScope === Ptyshark.SaveScope.DisplayedPackets ? "● " : "○ ") + qsTr("Displayed Only (%1)").arg(root.session.visibleCount)
                            textFormat: Text.PlainText
                            color: root.saveScope === Ptyshark.SaveScope.DisplayedPackets ? Theme.selectedFg : Theme.textDim
                            bold: root.saveScope === Ptyshark.SaveScope.DisplayedPackets
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                root.saveScope = Ptyshark.SaveScope.DisplayedPackets;
                                root.overwritePending = false;
                            }
                        }
                    }
                }
            }

            Text {
                id: listTopDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    top: scopeStrip.bottom
                }
                visible: !root.showingRecent
                height: visible ? 1 : 0
                text: "─".repeat(Math.max(1, width))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            // Footer strip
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
                    spacing: 2

                    Row {
                        id: footerActions
                        Layout.minimumWidth: footerActions.implicitWidth
                        Layout.preferredHeight: 1
                        spacing: 2

                        ActionPill {
                            visible: !root.overwritePending
                            keyText: qsTr("[Enter]")
                            labelText: root.isSaveMode ? qsTr("Save") : qsTr("Open")
                            onActivated: {
                                if (root.isSaveMode) {
                                    root.submitSave(false);
                                } else {
                                    root.submitOpen();
                                }
                            }
                        }

                        ActionPill {
                            visible: root.isSaveMode && !root.overwritePending
                            keyText: qsTr("[Tab]")
                            labelText: qsTr("Scope")
                            onActivated: root.toggleSaveScope()
                        }

                        ActionPill {
                            visible: root.overwritePending
                            keyText: "[Y]"
                            labelText: qsTr("Overwrite")
                            labelColor: Theme.accentRed
                            labelBold: true
                            onActivated: root.submitSave(true)
                        }

                        ActionPill {
                            visible: root.overwritePending
                            keyText: "[N]"
                            labelText: qsTr("Keep Existing")
                            onActivated: {
                                root.overwritePending = false;
                                root.pendingOverwritePath = "";
                                pathInput.focus = true;
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 0
                        horizontalAlignment: Qt.AlignRight
                        clip: true
                        text: {
                            if (root.overwritePending) {
                                return qsTr("File exists — overwrite?");
                            }
                            if (root.errorText.length > 0) {
                                return root.errorText;
                            }
                            if (root.fileBrowser.errorMessage.length > 0) {
                                return root.fileBrowser.errorMessage;
                            }
                            if (root.isSaveMode) {
                                return qsTr("Format: .pcapng (default), .pcap, .gz, .zst");
                            }
                            if (root.showingRecent) {
                                const n = root.settings.recentFiles.length;
                                return n === 1 ? qsTr("1 recent file") : qsTr("%1 recent files").arg(n);
                            }
                            return qsTr("%1 items").arg(root.fileBrowser.count);
                        }
                        textFormat: Text.PlainText
                        color: (root.overwritePending || root.errorText.length > 0 || root.fileBrowser.errorMessage.length > 0) ? Theme.accentRed : Theme.textDim
                        bold: root.overwritePending || root.errorText.length > 0
                    }
                }
            }

            // Path / Filename input row (hidden on Recent tab)
            Item {
                id: inputRow
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: footerBar.top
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
                        text: root.isSaveMode ? qsTr("Save as:") : qsTr("Path:")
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
                        placeholderText: root.isSaveMode ? qsTr("filename.pcapng") : qsTr("Type path or press Enter on highlighted file")

                        Keys.onPressed: event => {
                            const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
                            if (event.key === Qt.Key_Up) {
                                root.selectPrevious();
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Down) {
                                root.selectNext();
                                event.accepted = true;
                            } else if (event.key === Qt.Key_PageUp) {
                                root.pageMove(-fileLists.pageStep);
                                event.accepted = true;
                            } else if (event.key === Qt.Key_PageDown) {
                                root.pageMove(fileLists.pageStep);
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
                                if (!root.isSaveMode) {
                                    root.toggleOpenTab();
                                } else {
                                    root.toggleSaveScope();
                                }
                                event.accepted = true;
                            } else if (event.key === Qt.Key_D && ctrl && root.isSaveMode) {
                                root.toggleSaveScope();
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Escape) {
                                root.cancelDialog();
                                event.accepted = true;
                            } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                                if (root.isSaveMode) {
                                    root.submitSave(false);
                                } else {
                                    root.submitOpen();
                                }
                                event.accepted = true;
                            }
                        }
                    }
                }
            }

            Text {
                id: inputDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: inputRow.top
                }
                height: visible ? 1 : 0
                visible: !root.showingRecent && !Theme.hasSurfaceChrome
                text: "─".repeat(Math.max(1, width))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            FileDialogLists {
                id: fileLists
                anchors {
                    left: parent.left
                    right: parent.right
                    top: root.showingRecent ? titleBar.bottom : listTopDivider.bottom
                    topMargin: root.showingRecent ? 1 : 0
                    bottom: root.showingRecent ? footerBar.top : inputDivider.top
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
    }
}
