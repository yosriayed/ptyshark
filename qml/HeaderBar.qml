// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import QmlTui.Controls
import WiresharkTerminal

Panel {
    id: root

    required property CaptureController controller
    property bool following: true

    implicitHeight: 3
    border.style: Border.Rounded
    border.color: Theme.boxHeader
    color: "transparent"

    title: Row {
        spacing: 1

        Text {
            text: qsTr("Wireshark TUI")
            textFormat: Text.PlainText
            color: Theme.title
        }

        Text {
            text: {
                if (root.controller.capturing) {
                    return root.controller.captureInterface;
                }
                if (root.controller.captureStopped) {
                    return qsTr("%1 (stopped)").arg(root.controller.captureInterface);
                }
                if (root.controller.filename.length > 0) {
                    return root.controller.filename;
                }
                return qsTr("idle");
            }
            textFormat: Text.PlainText
            color: root.controller.capturing ? Theme.accentGreen : Theme.accentCyan
        }
    }

    titleTrailing: Row {
        id: headerTrailingRow
        spacing: 2

        Text {
            id: rateText
            visible: root.controller.capturing && (root.width >= 115 || (root.width >= 95 && !sparkItem.visible))
            text: root.controller.trafficRateFormatted
            textFormat: Text.PlainText
            color: Theme.accentCyan
            bold: true
        }

        ActivitySparkline {
            id: sparkItem
            visible: (root.controller.capturing || root.controller.totalCount > 0) && (root.width >= 115 || (root.width >= 95 && !root.controller.capturing))
            width: 16
            height: 1
            controller: root.controller
            points: root.controller.rateHistory
        }

        Text {
            id: statusText
            text: {
                if (root.controller.capturing) {
                    return root.following ? qsTr("[● Live]") : qsTr("[● Live (paused)]");
                }
                if (root.controller.captureStopped) {
                    return qsTr("[S] Resume  [❚❚ Stopped]");
                }
                if (root.controller.totalCount > 0) {
                    return qsTr("[● Ready]");
                }
                return qsTr("[I] Interface");
            }
            textFormat: Text.PlainText
            color: {
                if (root.controller.capturing) {
                    return root.following ? Theme.accentGreen : Theme.accentAmber;
                }
                if (root.controller.captureStopped || root.controller.busy) {
                    return Theme.accentAmber;
                }
                if (root.controller.filter.length > 0) {
                    return Theme.accentCyan;
                }
                return Theme.accentGreen;
            }
            bold: true
        }
    }

    Row {
        anchors {
            left: parent.left
            right: parent.right
            leftMargin: 1
            rightMargin: 1
            top: parent.top
        }
        clip: true
        spacing: 1

        Text {
            text: root.controller.totalCount > 0 ? qsTr("Total: %1 pkts (%2)").arg(root.controller.totalCount).arg(root.controller.totalBytesFormatted) : qsTr("Total: %1 pkts").arg(root.controller.totalCount)
            textFormat: Text.PlainText
            color: Theme.textPrimary
            bold: true
        }

        Text {
            text: "│"
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            readonly property real pct: root.controller.totalCount > 0 ? (root.controller.visibleCount * 100.0 / root.controller.totalCount) : 0.0
            text: qsTr("Visible: %1 (%2%)").arg(root.controller.visibleCount).arg(pct.toFixed(0))
            textFormat: Text.PlainText
            color: root.controller.visibleCount === root.controller.totalCount ? Theme.accentGreen : Theme.accentAmber
            bold: true
        }

        Text {
            text: "│"
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            text: root.controller.selectedFrame > 0 ? qsTr("Selected: Frame #%1").arg(root.controller.selectedFrame) : qsTr("Selected: Frame -")
            textFormat: Text.PlainText
            color: Theme.accentCyan
            bold: true
        }

        Text {
            visible: root.controller.selectedFrame > 0 && root.width >= 90
            text: "│"
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            visible: root.controller.selectedFrame > 0 && root.width >= 90
            text: qsTr("Size: %1 B").arg(root.controller.byteCount)
            textFormat: Text.PlainText
            color: Theme.textSecondary
        }

        Text {
            visible: (root.controller.loadMs > 0 || root.controller.filterMs > 0) && root.width >= 120
            text: "│"
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            visible: (root.controller.loadMs > 0 || root.controller.filterMs > 0) && root.width >= 120
            text: root.controller.filterMs > 0 ? qsTr("Filter: %1ms").arg(root.controller.filterMs) : qsTr("Load: %1ms").arg(root.controller.loadMs)
            textFormat: Text.PlainText
            color: Theme.textDim
        }
    }
}
