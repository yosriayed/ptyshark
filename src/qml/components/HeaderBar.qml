// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import QmlTui.Controls
import WiresharkTerminal

Panel {
    id: root

    required property CaptureController controller
    required property LiveCaptureController liveCapture
    required property TrafficTelemetry telemetry
    required property PacketBytesController packetBytes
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
                if (root.liveCapture.capturing) {
                    return root.liveCapture.captureInterface;
                }
                if (root.liveCapture.captureStopped) {
                    return qsTr("%1 (stopped)").arg(root.liveCapture.captureInterface);
                }
                if (root.controller.filename.length > 0) {
                    return root.controller.filename;
                }
                return qsTr("idle");
            }
            textFormat: Text.PlainText
            color: root.liveCapture.capturing ? Theme.accentGreen : Theme.accentCyan
        }
    }

    titleTrailing: Row {
        id: headerTrailingRow
        spacing: 2

        Text {
            id: rateText
            visible: root.liveCapture.capturing && (root.width >= LayoutMetrics.headerFullWidth || (root.width >= LayoutMetrics.headerCompactWidth && !sparkItem.visible))
            text: root.telemetry.trafficRateFormatted
            textFormat: Text.PlainText
            color: Theme.accentCyan
            bold: true
        }

        ActivitySparkline {
            id: sparkItem
            visible: (root.liveCapture.capturing || root.controller.totalCount > 0) && (root.width >= LayoutMetrics.headerFullWidth || (root.width >= LayoutMetrics.headerCompactWidth && !root.liveCapture.capturing))
            width: 16
            height: 1
            points: root.telemetry.rateHistory
            lowColor: Theme.sparkLow
            mediumColor: Theme.sparkMedium
            elevatedColor: Theme.sparkElevated
            highColor: Theme.sparkHigh
            criticalColor: Theme.sparkCritical
        }

        Text {
            id: statusText
            text: {
                if (root.controller.progressActive) {
                    return root.controller.progressCancellable ? qsTr("[%1% · Esc Cancel]").arg(root.controller.progressPercent) : qsTr("[%1%]").arg(root.controller.progressPercent);
                }
                if (root.liveCapture.capturing) {
                    return root.following ? qsTr("[● Live]") : qsTr("[● Live (paused)]");
                }
                if (root.liveCapture.captureStopped) {
                    return qsTr("[S] Resume  [❚❚ Stopped]");
                }
                if (root.controller.totalCount > 0) {
                    return qsTr("[● Ready]");
                }
                return qsTr("[I] Interface");
            }
            textFormat: Text.PlainText
            color: {
                if (root.controller.progressActive) {
                    return Theme.accentAmber;
                }
                if (root.liveCapture.capturing) {
                    return root.following ? Theme.accentGreen : Theme.accentAmber;
                }
                if (root.liveCapture.captureStopped || root.controller.busy) {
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
            text: root.controller.totalCount > 0 ? qsTr("Total: %1 pkts (%2)").arg(root.controller.totalCount).arg(root.telemetry.totalBytesFormatted) : qsTr("Total: %1 pkts").arg(root.controller.totalCount)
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
            visible: root.controller.selectedFrame > 0 && root.width >= LayoutMetrics.headerSizeWidth
            text: "│"
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            visible: root.controller.selectedFrame > 0 && root.width >= LayoutMetrics.headerSizeWidth
            text: {
                const sources = root.packetBytes.dataSources;
                const frameLen = (sources && sources.length > 0) ? Number(sources[0].length) : root.packetBytes.byteCount;
                return qsTr("Size: %1 B").arg(frameLen);
            }
            textFormat: Text.PlainText
            color: Theme.textSecondary
        }

        Text {
            visible: (root.telemetry.loadMs > 0 || root.telemetry.filterMs > 0) && root.width >= LayoutMetrics.headerTimingWidth
            text: "│"
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            visible: (root.telemetry.loadMs > 0 || root.telemetry.filterMs > 0) && root.width >= LayoutMetrics.headerTimingWidth
            text: root.telemetry.filterMs > 0 ? qsTr("Filter: %1ms").arg(root.telemetry.filterMs) : qsTr("Load: %1ms").arg(root.telemetry.loadMs)
            textFormat: Text.PlainText
            color: Theme.textDim
        }

        Text {
            visible: root.controller.markedCount > 0 && root.width >= LayoutMetrics.headerSizeWidth
            text: "│"
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            visible: root.controller.markedCount > 0 && root.width >= LayoutMetrics.headerSizeWidth
            text: qsTr("Marked: %1").arg(root.controller.markedCount)
            textFormat: Text.PlainText
            color: Theme.accentAmber
            bold: true
        }

        Text {
            visible: root.controller.ignoredCount > 0 && root.width >= LayoutMetrics.headerSizeWidth
            text: "│"
            textFormat: Text.PlainText
            color: Theme.divLine
        }

        Text {
            visible: root.controller.ignoredCount > 0 && root.width >= LayoutMetrics.headerSizeWidth
            text: qsTr("Ignored: %1").arg(root.controller.ignoredCount)
            textFormat: Text.PlainText
            color: Theme.textDim
        }
    }
}
