// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    required property CaptureController controller
    required property FileBrowserModel fileBrowser
    required property SettingsStore settings

    property int dialogMode: Wstui.FileDialogMode.Open
    property int openTab: 0 // 0 = Browse, 1 = Recent Files
    property int saveScope: Wstui.SaveScope.AllPackets
    property int selectedIndex: 0
    property int recentSelectedIndex: 0
    property bool overwritePending: false
    property string pendingOverwritePath: ""
    property string errorText: ""

    readonly property bool isSaveMode: root.dialogMode === Wstui.FileDialogMode.Save
    readonly property bool showingRecent: !root.isSaveMode && root.openTab === 1

    signal fileOpened(string path)
    signal fileSaved(string path)
    signal cancelled

    function openForLoad(): void {
        root.dialogMode = Wstui.FileDialogMode.Open;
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
        root.dialogMode = Wstui.FileDialogMode.Save;
        root.openTab = 0;
        root.saveScope = Wstui.SaveScope.AllPackets;
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        root.selectedIndex = 0;
        root.fileBrowser.refresh();
        const isLive = root.controller.liveCapture.captureInterface.length > 0;
        pathInput.text = root.fileBrowser.defaultSaveFilename(root.controller.filename, isLive);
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
        root.saveScope = (root.saveScope === Wstui.SaveScope.AllPackets) ? Wstui.SaveScope.DisplayedPackets : Wstui.SaveScope.AllPackets;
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
        if (root.controller.open(target)) {
            root.close();
            root.fileOpened(target);
        } else {
            root.errorText = root.controller.status;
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
            if (root.controller.open(fullPath)) {
                root.close();
                root.fileOpened(fullPath);
            } else {
                root.errorText = root.controller.status;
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
        const res = root.controller.saveCapture(raw, root.saveScope, allowOverwrite);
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
        if (root.controller.open(resolved)) {
            root.close();
            root.fileOpened(resolved);
        } else {
            root.errorText = root.controller.status;
        }
    }

    component ActionPill: Item {
        id: pill
        property string keyText: ""
        property string labelText: ""
        property color labelColor: Theme.textDim
        property bool labelBold: false

        signal activated

        implicitWidth: pillRow.implicitWidth
        implicitHeight: 1
        width: pillRow.implicitWidth
        height: 1

        Row {
            id: pillRow
            spacing: 1

            Text {
                text: pill.keyText
                textFormat: Text.PlainText
                color: Theme.accentAmber
                bold: true
            }
            Text {
                text: pill.labelText
                textFormat: Text.PlainText
                color: pill.labelColor
                bold: pill.labelBold
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: pill.activated()
        }
    }

    anchors.centerIn: parent
    width: Math.min(parent ? Math.max(40, parent.width - 4) : 84, 96)
    height: Math.min(parent ? Math.max(14, parent.height - 4) : 22, 26)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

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
            root.pageMove(-Math.max(1, fileListView.height - 1));
        } else if (event.key === Qt.Key_PageDown) {
            root.pageMove(Math.max(1, fileListView.height - 1));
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
        border.style: Border.Rounded
        border.color: Theme.borderFocus

        Item {
            id: innerArea
            anchors.fill: parent

            // Title bar
            RowLayout {
                id: titleBar
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                    leftMargin: 2
                    rightMargin: 2
                }
                height: 1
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

            Text {
                id: topDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    top: titleBar.bottom
                }
                height: 1
                text: "─".repeat(Math.max(1, width))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            // Current directory strip (hidden on Recent tab)
            RowLayout {
                id: dirStrip
                anchors {
                    left: parent.left
                    right: parent.right
                    top: topDivider.bottom
                    leftMargin: 2
                    rightMargin: 2
                }
                height: visible ? 1 : 0
                visible: !root.showingRecent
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

            // Save scope row (only in Save mode)
            Row {
                id: scopeStrip
                anchors {
                    left: parent.left
                    right: parent.right
                    top: dirStrip.bottom
                    leftMargin: 2
                    rightMargin: 2
                }
                height: visible ? 1 : 0
                visible: root.isSaveMode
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
                        color: root.saveScope === Wstui.SaveScope.AllPackets ? Theme.selectedBg : "transparent"
                    }
                    Text {
                        id: allScopeText
                        anchors.centerIn: parent
                        text: (root.saveScope === Wstui.SaveScope.AllPackets ? "● " : "○ ") + qsTr("All Packets (%1)").arg(root.controller.totalCount)
                        textFormat: Text.PlainText
                        color: root.saveScope === Wstui.SaveScope.AllPackets ? Theme.selectedFg : Theme.textDim
                        bold: root.saveScope === Wstui.SaveScope.AllPackets
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            root.saveScope = Wstui.SaveScope.AllPackets;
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
                        color: root.saveScope === Wstui.SaveScope.DisplayedPackets ? Theme.selectedBg : "transparent"
                    }
                    Text {
                        id: dispScopeText
                        anchors.centerIn: parent
                        text: (root.saveScope === Wstui.SaveScope.DisplayedPackets ? "● " : "○ ") + qsTr("Displayed Only (%1)").arg(root.controller.visibleCount)
                        textFormat: Text.PlainText
                        color: root.saveScope === Wstui.SaveScope.DisplayedPackets ? Theme.selectedFg : Theme.textDim
                        bold: root.saveScope === Wstui.SaveScope.DisplayedPackets
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            root.saveScope = Wstui.SaveScope.DisplayedPackets;
                            root.overwritePending = false;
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
            RowLayout {
                id: footerBar
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    leftMargin: 2
                    rightMargin: 2
                }
                height: 1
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

            Text {
                id: bottomDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: footerBar.top
                }
                height: 1
                text: "─".repeat(Math.max(1, width))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            // Path / Filename input row (hidden on Recent tab)
            RowLayout {
                id: inputRow
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: bottomDivider.top
                    leftMargin: 2
                    rightMargin: 2
                }
                height: visible ? 1 : 0
                visible: !root.showingRecent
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
                            root.pageMove(-Math.max(1, fileListView.height - 1));
                            event.accepted = true;
                        } else if (event.key === Qt.Key_PageDown) {
                            root.pageMove(Math.max(1, fileListView.height - 1));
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

            Text {
                id: inputDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: inputRow.top
                }
                height: visible ? 1 : 0
                visible: !root.showingRecent
                text: "─".repeat(Math.max(1, width))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            // Directory browser list
            ListView {
                id: fileListView
                objectName: "fileListView"
                visible: !root.showingRecent
                anchors {
                    left: parent.left
                    right: parent.right
                    top: listTopDivider.bottom
                    bottom: inputDivider.top
                }
                rightPadding: 1
                clip: true
                reuseItems: true
                focusPolicy: Qt.NoFocus
                model: root.fileBrowser
                currentIndex: root.selectedIndex

                delegate: Item {
                    id: fileDelegate
                    required property int index
                    required property string name
                    required property bool isDir
                    required property bool isCapture
                    required property string sizeFormatted

                    readonly property bool isCurrent: fileDelegate.index === root.selectedIndex

                    width: Math.max(1, fileListView.width - fileListView.rightPadding)
                    height: 1

                    Rectangle {
                        anchors.fill: parent
                        color: fileDelegate.isCurrent ? Theme.selectedBg : "transparent"
                    }

                    RowLayout {
                        anchors {
                            fill: parent
                            leftMargin: 2
                            rightMargin: 2
                        }
                        spacing: 1

                        Text {
                            Layout.preferredWidth: 2
                            Layout.minimumWidth: 2
                            text: fileDelegate.isCurrent ? "▸ " : "  "
                            textFormat: Text.PlainText
                            color: Theme.selectedFg
                            bold: true
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 0
                            clip: true
                            text: fileDelegate.name
                            textFormat: Text.PlainText
                            color: fileDelegate.isCurrent ? Theme.selectedFg : (fileDelegate.isDir ? Theme.accentCyan : (fileDelegate.isCapture ? Theme.accentGreen : Theme.textPrimary))
                            bold: fileDelegate.isCurrent || fileDelegate.isDir || fileDelegate.isCapture
                        }

                        Text {
                            Layout.minimumWidth: 10
                            horizontalAlignment: Qt.AlignRight
                            text: fileDelegate.sizeFormatted
                            textFormat: Text.PlainText
                            color: fileDelegate.isCurrent ? Theme.selectedFg : Theme.textDim
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            root.selectedIndex = fileDelegate.index;
                            root.activateBrowseRow(fileDelegate.index);
                        }
                    }
                }
            }

            // Recent files list (Open mode, Recent tab)
            ListView {
                id: recentListView
                objectName: "recentListView"
                visible: root.showingRecent
                anchors {
                    left: parent.left
                    right: parent.right
                    top: listTopDivider.bottom
                    bottom: bottomDivider.top
                }
                rightPadding: 1
                clip: true
                focusPolicy: Qt.NoFocus
                model: root.settings.recentFiles
                currentIndex: root.recentSelectedIndex

                delegate: Item {
                    id: recentDelegate
                    required property int index
                    required property string modelData

                    readonly property bool isCurrent: recentDelegate.index === root.recentSelectedIndex
                    readonly property bool existsOnDisk: root.fileBrowser.fileExists(recentDelegate.modelData)

                    width: Math.max(1, recentListView.width - recentListView.rightPadding)
                    height: 1

                    Rectangle {
                        anchors.fill: parent
                        color: recentDelegate.isCurrent ? Theme.selectedBg : "transparent"
                    }

                    RowLayout {
                        anchors {
                            fill: parent
                            leftMargin: 2
                            rightMargin: 2
                        }
                        spacing: 1

                        Text {
                            Layout.preferredWidth: 2
                            Layout.minimumWidth: 2
                            text: recentDelegate.isCurrent ? "▸ " : "  "
                            textFormat: Text.PlainText
                            color: Theme.selectedFg
                            bold: true
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 0
                            clip: true
                            text: recentDelegate.modelData
                            textFormat: Text.PlainText
                            color: recentDelegate.isCurrent ? Theme.selectedFg : (recentDelegate.existsOnDisk ? Theme.accentGreen : Theme.textDim)
                            bold: recentDelegate.isCurrent
                        }

                        Text {
                            visible: !recentDelegate.existsOnDisk
                            text: qsTr("[missing]")
                            textFormat: Text.PlainText
                            color: recentDelegate.isCurrent ? Theme.selectedFg : Theme.accentRed
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            root.recentSelectedIndex = recentDelegate.index;
                            root.openSelectedRecent();
                        }
                    }
                }
            }

            Text {
                visible: root.showingRecent && root.settings.recentFiles.length === 0
                anchors {
                    left: parent.left
                    top: listTopDivider.bottom
                    leftMargin: 3
                    topMargin: 1
                }
                text: qsTr("No recent capture files yet.")
                textFormat: Text.PlainText
                color: Theme.textDim
            }
        }
    }
}
