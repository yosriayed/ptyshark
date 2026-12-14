// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

RowLayout {
    id: root

    required property FollowStreamModel followModel
    required property bool hasMultiSelection
    required property int selectionCount
    required property int currentIndex
    required property int containerWidth

    signal applyFilterRequested
    signal copyRequested
    signal findRequested
    signal exportRequested
    signal loadMoreRequested
    signal jumpToPacketRequested
    signal copyLineRequested

    readonly property bool hasStatus: root.followModel.statusMessage.length > 0
    readonly property bool compactForStatus: root.hasStatus && root.containerWidth < 130

    height: 1
    spacing: 2

    Row {
        id: footerActionsRow
        Layout.minimumWidth: footerActionsRow.implicitWidth
        Layout.preferredHeight: 1
        spacing: root.containerWidth >= 96 && !root.compactForStatus ? 2 : 1

        ActionPill {
            visible: !root.followModel.loading
            keyText: qsTr("[Enter]")
            labelText: root.containerWidth >= 104 && !root.compactForStatus ? qsTr("Apply Filter") : qsTr("Apply")
            onActivated: root.applyFilterRequested()
        }

        ActionPill {
            visible: !root.followModel.loading
            keyText: "[Y]"
            labelText: root.hasMultiSelection ? qsTr("Copy Sel (%1L)").arg(root.selectionCount) : (root.containerWidth >= 96 && !root.compactForStatus ? qsTr("Copy Stream") : qsTr("Copy"))
            onActivated: root.copyRequested()
        }

        ActionPill {
            visible: !root.followModel.loading
            keyText: "[/]"
            labelText: qsTr("Find")
            onActivated: root.findRequested()
        }

        ActionPill {
            visible: !root.followModel.loading && root.followModel.valid
            keyText: "[E]"
            labelText: qsTr("Export")
            onActivated: root.exportRequested()
        }

        ActionPill {
            visible: !root.followModel.loading && root.followModel.canLoadMore
            keyText: "[L]"
            labelText: qsTr("More")
            labelColor: Theme.accentGreen
            labelBold: true
            onActivated: root.loadMoreRequested()
        }

        ActionPill {
            visible: !root.followModel.loading && !root.compactForStatus && root.containerWidth >= 96
            keyText: "[J]"
            labelText: qsTr("Pkt")
            onActivated: root.jumpToPacketRequested()
        }

        ActionPill {
            visible: !root.followModel.loading && !root.hasMultiSelection && !root.compactForStatus && !root.followModel.canLoadMore && root.containerWidth >= 112
            keyText: "[⇧Y]"
            labelText: qsTr("Line")
            onActivated: root.copyLineRequested()
        }

        Text {
            visible: !root.followModel.loading && !root.hasMultiSelection && !root.compactForStatus && !root.followModel.canLoadMore && root.containerWidth >= 130
            text: qsTr("⇧↑↓ Select")
            textFormat: Text.PlainText
            color: Theme.textDim
        }
    }

    Text {
        id: statusLabel
        Layout.fillWidth: true
        Layout.preferredWidth: 0
        horizontalAlignment: statusLabel.text.length > statusLabel.width ? Qt.AlignLeft : Qt.AlignRight
        clip: true
        text: {
            if (root.followModel.loading) {
                return qsTr("Loading stream…");
            }
            if (root.followModel.exporting) {
                return qsTr("Exporting stream…");
            }
            if (root.followModel.statusMessage.length > 0) {
                return root.followModel.statusMessage;
            }
            if (root.hasMultiSelection) {
                return qsTr("Selected %1 lines").arg(root.selectionCount);
            }
            if (root.followModel.count > 0) {
                return qsTr("Line %1/%2").arg(root.currentIndex + 1).arg(root.followModel.count);
            }
            return "";
        }
        textFormat: Text.PlainText
        color: root.followModel.statusMessage.length > 0 ? Theme.accentGreen : ((root.hasMultiSelection || root.followModel.loading || root.followModel.exporting) ? Theme.accentAmber : Theme.hiFg)
    }
}
