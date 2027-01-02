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
    required property RunSessionController runSession

    property int saveScope: Ptyshark.SaveScope.AllPackets
    property bool embedTlsSecrets: false
    property int selectedIndex: 0
    property bool overwritePending: false
    property string pendingOverwritePath: ""
    property string errorText: ""

    readonly property bool showTlsSecretsOption: root.session.hasTlsSecrets || root.runSession.decryptActive || root.runSession.decryptedKeyCount > 0 || root.runSession.embedSecretsDefault

    signal fileSaved(string path)
    signal cancelled

    function openForSave(): void {
        root.saveScope = Ptyshark.SaveScope.AllPackets;
        root.embedTlsSecrets = root.runSession.embedSecretsDefault && root.showTlsSecretsOption;
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        root.selectedIndex = 0;
        root.fileBrowser.refresh();
        pathInput.text = root.session.defaultSaveFilename();
        root.open();
        pathInput.focus = true;
        pathInput.selectAll();
    }

    function toggleEmbedTlsSecrets(): void {
        if (!root.showTlsSecretsOption) {
            return;
        }
        root.embedTlsSecrets = !root.embedTlsSecrets;
        root.errorText = "";
    }

    function cancelDialog(): void {
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        root.close();
        root.cancelled();
    }

    function toggleSaveScope(): void {
        root.saveScope = (root.saveScope === Ptyshark.SaveScope.AllPackets) ? Ptyshark.SaveScope.DisplayedPackets : Ptyshark.SaveScope.AllPackets;
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
    }

    function selectPrevious(): void {
        if (root.selectedIndex > 0) {
            root.selectedIndex--;
        }
    }

    function selectNext(): void {
        if (root.selectedIndex < root.fileBrowser.count - 1) {
            root.selectedIndex++;
        }
    }

    function pageMove(delta: int): void {
        const count = root.fileBrowser.count;
        if (count > 0) {
            root.selectedIndex = Math.max(0, Math.min(count - 1, root.selectedIndex + delta));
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
                root.errorText = "";
                root.overwritePending = false;
                root.pendingOverwritePath = "";
            }
            return;
        }
        pathInput.text = name;
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        pathInput.focus = true;
    }

    function submitSave(allowOverwrite: bool): void {
        const raw = allowOverwrite && root.pendingOverwritePath.length > 0 ? root.pendingOverwritePath : pathInput.text.trim();
        if (raw.length === 0) {
            root.errorText = qsTr("Enter a filename to save");
            return;
        }
        if (root.fileBrowser.isDirectory(raw)) {
            if (root.fileBrowser.navigateTo(raw)) {
                root.selectedIndex = 0;
                root.errorText = "";
                root.overwritePending = false;
                root.pendingOverwritePath = "";
            }
            return;
        }
        const resolved = root.fileBrowser.resolvePath(raw);
        if (!allowOverwrite && root.fileBrowser.fileExists(resolved)) {
            root.overwritePending = true;
            root.pendingOverwritePath = resolved;
            root.errorText = "";
            root.forceActiveFocus();
            return;
        }
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        root.close();
        const res = root.session.saveCapture(resolved, root.saveScope, allowOverwrite, root.embedTlsSecrets);
        if (res.ok) {
            root.fileSaved(String(res.path || resolved));
        } else {
            root.cancelled();
        }
    }

    function handleNavigationKey(event: KeyEvent): bool {
        const ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
        if (event.key === Qt.Key_Escape) {
            root.cancelDialog();
            return true;
        }
        if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab || (event.key === Qt.Key_D && ctrl)) {
            root.toggleSaveScope();
            return true;
        }
        if (event.key === Qt.Key_K && ctrl && root.showTlsSecretsOption) {
            root.toggleEmbedTlsSecrets();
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
            root.submitSave(false);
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
        root.overwritePending = false;
        root.pendingOverwritePath = "";
        root.errorText = "";
        root.cancelled();
    }

    Keys.onPressed: event => {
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
        if (!root.handleNavigationKey(event)) {
            if (event.key === Qt.Key_Backspace && !pathInput.activeFocus) {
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

        Text {
            Layout.fillWidth: true
            clip: true
            text: qsTr("Save / Export Capture")
            textFormat: Text.PlainText
            color: Theme.title
            bold: true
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

        Row {
            id: footerActions
            Layout.minimumWidth: footerActions.implicitWidth
            Layout.preferredHeight: 1
            spacing: 2

            ActionPill {
                visible: !root.overwritePending
                keyText: qsTr("[Enter]")
                labelText: qsTr("Save")
                onActivated: root.submitSave(false)
            }

            ActionPill {
                visible: !root.overwritePending
                keyText: qsTr("[Tab]")
                labelText: qsTr("Scope")
                onActivated: root.toggleSaveScope()
            }

            ActionPill {
                visible: !root.overwritePending && root.showTlsSecretsOption
                keyText: qsTr("[Ctrl+K]")
                labelText: qsTr("TLS DSB")
                labelColor: root.embedTlsSecrets ? Theme.accentAmber : Theme.textSecondary
                onActivated: root.toggleEmbedTlsSecrets()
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
            horizontalAlignment: text.length > width ? Qt.AlignLeft : Qt.AlignRight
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
                if (root.embedTlsSecrets) {
                    return qsTr("⚠ .pcapng will include TLS keys");
                }
                return qsTr("Format: .pcapng (default), .pcap, .gz, .zst");
            }
            textFormat: Text.PlainText
            color: (root.overwritePending || root.errorText.length > 0 || root.fileBrowser.errorMessage.length > 0) ? Theme.accentRed : (root.embedTlsSecrets ? Theme.accentAmber : Theme.textDim)
            bold: root.overwritePending || root.errorText.length > 0 || root.embedTlsSecrets
        }
    }

    // Current directory strip
    Item {
        id: dirStrip
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
        }
        height: 1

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

    // Save scope row
    Item {
        id: scopeStrip
        anchors {
            left: parent.left
            right: parent.right
            top: dirStrip.bottom
        }
        height: 1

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

            SelectablePill {
                selected: root.saveScope === Ptyshark.SaveScope.AllPackets
                text: (root.saveScope === Ptyshark.SaveScope.AllPackets ? "● " : "○ ") + qsTr("All Packets (%1)").arg(root.session.totalCount)
                onClicked: {
                    root.saveScope = Ptyshark.SaveScope.AllPackets;
                    root.overwritePending = false;
                    root.pendingOverwritePath = "";
                }
            }

            SelectablePill {
                selected: root.saveScope === Ptyshark.SaveScope.DisplayedPackets
                text: (root.saveScope === Ptyshark.SaveScope.DisplayedPackets ? "● " : "○ ") + qsTr("Displayed Only (%1)").arg(root.session.visibleCount)
                onClicked: {
                    root.saveScope = Ptyshark.SaveScope.DisplayedPackets;
                    root.overwritePending = false;
                    root.pendingOverwritePath = "";
                }
            }

            SelectablePill {
                visible: root.showTlsSecretsOption
                selected: root.embedTlsSecrets
                text: (root.embedTlsSecrets ? "☑ " : "☐ ") + qsTr("Embed TLS Secrets (DSB)")
                onClicked: root.toggleEmbedTlsSecrets()
            }
        }
    }

    HorizontalRule {
        id: listTopDivider
        anchors {
            left: parent.left
            right: parent.right
            top: scopeStrip.bottom
        }
    }

    // Filename input row
    Item {
        id: inputRow
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        height: 1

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
                text: qsTr("Save as:")
                textFormat: Text.PlainText
                color: Theme.accentAmber
                bold: true
            }

            TextInput {
                id: pathInput
                objectName: "saveDialogInput"
                visible: !root.overwritePending
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                Layout.minimumWidth: 10
                Layout.preferredHeight: 1
                color: Theme.title
                cursorVisible: true
                placeholderText: qsTr("filename.pcapng")

                Keys.onPressed: event => {
                    if (root.handleNavigationKey(event)) {
                        event.accepted = true;
                    }
                }
            }

            Text {
                visible: root.overwritePending
                Layout.fillWidth: true
                Layout.preferredWidth: 0
                clip: true
                text: root.pendingOverwritePath
                textFormat: Text.PlainText
                color: Theme.accentRed
                bold: true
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
        visible: !Theme.hasSurfaceChrome
    }

    FileDialogLists {
        id: fileLists
        anchors {
            left: parent.left
            right: parent.right
            top: listTopDivider.bottom
            bottom: inputDivider.top
        }
        fileBrowser: root.fileBrowser
        settings: root.settings
        popupVisible: root.visible
        showingRecent: false
        selectedIndex: root.selectedIndex
        recentSelectedIndex: 0
        onBrowseRowActivated: row => {
            root.selectedIndex = row;
            root.activateBrowseRow(row);
        }
    }
}
