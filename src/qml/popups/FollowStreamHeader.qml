// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Column {
    id: root

    required property FollowStreamModel followModel
    required property bool hasMultipleProtocols
    required property bool nativeMouseMode
    required property bool searchBarOpen
    required property bool exportBarOpen
    required property bool exportOverwritePending
    required property string exportPendingPath

    readonly property bool searchInputActive: searchInput.activeFocus
    readonly property bool exportInputActive: exportInput.activeFocus
    readonly property string exportInputText: exportInput.text

    signal cycleProtocolRequested
    signal toggleDirectionRequested
    signal toggleFormatRequested
    signal nextStreamRequested
    signal nextSubStreamRequested
    signal toggleMouseModeRequested
    signal searchTextEdited(string text)
    signal searchSubmitted(string text, bool backwards)
    signal searchClosed
    signal exportSubmitted(string path, bool allowOverwrite)
    signal exportClosed

    function resetInputs(): void {
        searchInput.text = "";
        exportInput.text = "";
    }

    function focusSearchInput(initialText: string): void {
        searchInput.text = initialText;
        searchInput.focus = true;
        searchInput.selectAll();
    }

    function blurSearchInput(clearText: bool): void {
        searchInput.focus = false;
        if (clearText) {
            searchInput.text = "";
        }
    }

    function focusExportInput(initialText: string): void {
        exportInput.text = initialText;
        exportInput.focus = true;
        exportInput.selectAll();
    }

    function blurExportInput(): void {
        exportInput.focus = false;
    }

    spacing: 0

    // Endpoints & byte counters
    RowLayout {
        width: parent.width
        height: 1
        spacing: 2

        Text {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            text: (root.followModel.clientEndpoint.length > 0 ? root.followModel.clientEndpoint : qsTr("Client")) + " ⇄ " + (root.followModel.serverEndpoint.length > 0 ? root.followModel.serverEndpoint : qsTr("Server"))
            textFormat: Text.PlainText
            color: Theme.textPrimary
            bold: true
            clip: true
        }

        Row {
            spacing: 1

            Text {
                visible: root.width >= LayoutMetrics.followHeaderClientWidth
                text: qsTr("Client: %1 B").arg(root.followModel.clientBytes)
                textFormat: Text.PlainText
                color: Theme.accentCyan
            }

            Text {
                visible: root.width >= LayoutMetrics.followHeaderServerWidth
                text: "·"
                textFormat: Text.PlainText
                color: Theme.divLine
            }

            Text {
                visible: root.width >= LayoutMetrics.followHeaderServerWidth
                text: qsTr("Server: %1 B").arg(root.followModel.serverBytes)
                textFormat: Text.PlainText
                color: Theme.accentAmber
            }

            Text {
                visible: root.width >= LayoutMetrics.followHeaderTotalWidth
                text: "·"
                textFormat: Text.PlainText
                color: Theme.divLine
            }

            Text {
                visible: root.width >= LayoutMetrics.followHeaderTotalWidth
                text: qsTr("Total: %1 B").arg(root.followModel.totalBytes)
                textFormat: Text.PlainText
                color: Theme.textDim
            }
        }
    }

    // Stream mode & protocol controls
    Row {
        width: parent.width
        height: 1
        clip: true
        spacing: root.width >= 82 ? 2 : 1

        ActionPill {
            visible: root.hasMultipleProtocols
            keyText: "[P]"
            labelText: {
                const idx = root.followModel.availableProtocols.indexOf(root.followModel.proto);
                const pos = (idx >= 0 ? idx + 1 : 1) + "/" + root.followModel.availableProtocols.length;
                return root.followModel.proto + " (" + pos + ")";
            }
            labelColor: Theme.accentGreen
            labelBold: true
            onActivated: root.cycleProtocolRequested()
        }

        ActionPill {
            keyText: "[D]"
            labelText: root.followModel.direction === Ptyshark.FollowDirection.Both ? qsTr("Both Hosts") : (root.followModel.direction === Ptyshark.FollowDirection.ClientToServer ? qsTr("Client → Server") : qsTr("Server → Client"))
            labelColor: Theme.hiFg
            labelBold: true
            onActivated: root.toggleDirectionRequested()
        }

        ActionPill {
            keyText: "[H]"
            labelText: root.followModel.format === Ptyshark.FollowFormat.Ascii ? qsTr("ASCII") : qsTr("Hex Dump")
            labelColor: Theme.hiFg
            labelBold: true
            onActivated: root.toggleFormatRequested()
        }

        ActionPill {
            keyText: "[←→]"
            labelText: {
                if (root.width < 88 && root.followModel.hasSubStream) {
                    return root.followModel.streamCount > 0 ? qsTr("%1/%2").arg(root.followModel.streamId).arg(root.followModel.streamCount) : qsTr("#%1").arg(root.followModel.streamId);
                }
                if (root.width < 88) {
                    return root.followModel.streamCount > 0 ? qsTr("Str:%1/%2").arg(root.followModel.streamId).arg(root.followModel.streamCount) : qsTr("Str:%1").arg(root.followModel.streamId);
                }
                return root.followModel.streamCount > 0 ? qsTr("Stream: %1 of %2").arg(root.followModel.streamId).arg(root.followModel.streamCount) : qsTr("Stream: %1").arg(root.followModel.streamId);
            }
            labelColor: Theme.accentCyan
            onActivated: root.nextStreamRequested()
        }

        ActionPill {
            visible: root.followModel.hasSubStream
            keyText: "[,/.]"
            labelText: qsTr("Sub: %1").arg(root.followModel.subStreamId)
            labelColor: Theme.accentCyan
            onActivated: root.nextSubStreamRequested()
        }

        ActionPill {
            keyText: "[M]"
            labelText: root.width < 88 ? (root.nativeMouseMode ? qsTr("Native") : qsTr("App")) : qsTr("Mouse: %1").arg(root.nativeMouseMode ? qsTr("Native") : qsTr("App"))
            labelColor: root.nativeMouseMode ? Theme.accentGreen : Theme.hiFg
            labelBold: true
            onActivated: root.toggleMouseModeRequested()
        }
    }

    // Inline in-stream search row (toggled with '/')
    RowLayout {
        id: streamSearchRow
        width: parent.width
        height: visible ? 1 : 0
        visible: root.searchBarOpen
        spacing: 1

        Text {
            Layout.minimumWidth: implicitWidth
            text: qsTr("Search:")
            textFormat: Text.PlainText
            color: Theme.accentCyan
            bold: true
        }

        TextInput {
            id: searchInput
            objectName: "followSearchInput"
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            Layout.minimumWidth: 10
            Layout.preferredHeight: 1
            color: Theme.title
            cursorVisible: true
            placeholderText: qsTr("Find text in stream… (Enter to jump, Esc to close)")

            onTextChanged: {
                if (root.searchBarOpen) {
                    root.searchTextEdited(text);
                }
            }

            Keys.onPressed: event => {
                const shift = (event.modifiers & Qt.ShiftModifier) !== 0;
                if (event.key === Qt.Key_Escape) {
                    root.searchClosed();
                    event.accepted = true;
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    root.searchSubmitted(searchInput.text, shift);
                    event.accepted = true;
                }
            }
        }

        Text {
            text: root.followModel.searchQuery.length === 0 ? "" : (root.followModel.searchMatchCount > 0 ? qsTr("%1/%2").arg(root.followModel.currentSearchMatch).arg(root.followModel.searchMatchCount) : qsTr("0 matches"))
            textFormat: Text.PlainText
            color: root.followModel.searchMatchCount > 0 ? Theme.accentGreen : Theme.accentRed
            bold: true
        }
    }

    // Inline full-stream export row (toggled with 'E')
    RowLayout {
        id: streamExportRow
        width: parent.width
        height: visible ? 1 : 0
        visible: root.exportBarOpen
        spacing: 1

        Text {
            Layout.minimumWidth: implicitWidth
            text: qsTr("Export:")
            textFormat: Text.PlainText
            color: Theme.accentAmber
            bold: true
        }

        TextInput {
            id: exportInput
            objectName: "followExportInput"
            visible: !root.exportOverwritePending
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            Layout.minimumWidth: 10
            Layout.preferredHeight: 1
            color: Theme.title
            cursorVisible: true
            placeholderText: qsTr("Destination file path… (Enter to export full stream, Esc to cancel)")

            Keys.onPressed: event => {
                if (event.key === Qt.Key_Escape) {
                    root.exportClosed();
                    event.accepted = true;
                } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                    root.exportSubmitted(exportInput.text, false);
                    event.accepted = true;
                }
            }
        }

        Text {
            visible: root.exportOverwritePending
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            clip: true
            text: {
                const raw = root.exportPendingPath;
                const sep = Math.max(raw.lastIndexOf("/"), raw.lastIndexOf("\\"));
                const displayName = sep >= 0 ? raw.slice(sep + 1) : raw;
                return qsTr("File exists — overwrite? (%1)").arg(displayName);
            }
            textFormat: Text.PlainText
            color: Theme.accentRed
            bold: true
        }

        ActionPill {
            visible: root.exportOverwritePending
            keyText: "[Y]"
            labelText: qsTr("Overwrite")
            labelColor: Theme.accentRed
            labelBold: true
            onActivated: root.exportSubmitted(exportInput.text, true)
        }

        ActionPill {
            visible: root.exportOverwritePending
            keyText: "[N]"
            labelText: qsTr("Cancel")
            onActivated: root.exportClosed()
        }
    }
}
