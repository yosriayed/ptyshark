// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    required property FileBrowserModel fileBrowser
    required property SettingsStore settings
    required property bool popupVisible
    required property bool showingRecent
    required property int selectedIndex
    required property int recentSelectedIndex
    readonly property int pageStep: Math.max(1, root.height - 1)

    signal browseRowActivated(int row)
    signal recentRowActivated(int row)

    function elideLeftPath(path: string, maxCols: int): string {
        if (!path || path.length <= maxCols || maxCols <= 3) {
            return path;
        }
        const suffixLen = maxCols - 1;
        const slashIdx = path.indexOf("/", path.length - suffixLen);
        if (slashIdx >= 0 && slashIdx < path.length - 1) {
            return "…" + path.slice(slashIdx);
        }
        return "…" + path.slice(path.length - suffixLen);
    }

    ListView {
        id: fileListView
        objectName: "fileListView"
        visible: !root.showingRecent
        anchors.fill: parent
        rightPadding: 1
        clip: true
        reuseItems: true
        focusPolicy: Qt.NoFocus
        model: (root.popupVisible && !root.showingRecent) ? root.fileBrowser : null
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
                    const idx = fileDelegate.index;
                    Qt.callLater(root.browseRowActivated, idx);
                }
            }
        }
    }

    ListView {
        id: recentListView
        objectName: "recentListView"
        visible: root.showingRecent
        anchors.fill: parent
        rightPadding: 1
        clip: true
        reuseItems: true
        focusPolicy: Qt.NoFocus
        model: (root.popupVisible && root.showingRecent) ? root.settings.recentFiles : []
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
                    text: root.elideLeftPath(recentDelegate.modelData, Math.max(12, recentDelegate.width - 6 - (recentDelegate.existsOnDisk ? 0 : 10)))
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
                    const idx = recentDelegate.index;
                    Qt.callLater(root.recentRowActivated, idx);
                }
            }
        }
    }

    Text {
        visible: root.showingRecent && root.settings.recentFiles.length === 0
        anchors {
            left: parent.left
            top: parent.top
            leftMargin: 3
            topMargin: 1
        }
        text: qsTr("No recent capture files yet.")
        textFormat: Text.PlainText
        color: Theme.textDim
    }
}
