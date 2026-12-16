// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Item {
    id: root

    required property CaptureSession session
    required property LiveCaptureController liveCapture
    required property TrafficTelemetry telemetry
    required property PacketBytesController packetBytes
    property bool following: true

    readonly property bool isFiltered: root.session.totalCount > 0 && root.session.visibleCount !== root.session.totalCount

    implicitHeight: 1

    Rectangle {
        anchors.fill: parent
        color: Theme.chromeBg
    }

    RowLayout {
        anchors {
            fill: parent
            leftMargin: 1
            rightMargin: 1
        }
        spacing: 2

        Item {
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            Layout.preferredHeight: 1
            clip: true

            Row {
                anchors.fill: parent
                spacing: 1

                Text {
                    text: qsTr("ptyshark")
                    textFormat: Text.PlainText
                    color: Theme.title
                    bold: true
                }

                Text {
                    text: {
                        if (root.liveCapture.capturing) {
                            return root.liveCapture.captureInterface;
                        }
                        if (root.liveCapture.captureStopped) {
                            return qsTr("%1 (stopped)").arg(root.liveCapture.captureInterface);
                        }
                        if (root.session.filename.length > 0) {
                            return root.session.filename;
                        }
                        return qsTr("idle");
                    }
                    textFormat: Text.PlainText
                    color: root.liveCapture.capturing ? Theme.accentGreen : Theme.accentCyan
                }

                Text {
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    text: root.session.totalCount > 0 ? qsTr("Total: %1 pkts (%2)").arg(root.session.totalCount).arg(root.telemetry.totalBytesFormatted) : qsTr("Total: %1 pkts").arg(root.session.totalCount)
                    textFormat: Text.PlainText
                    color: Theme.textPrimary
                    bold: true
                }

                Text {
                    visible: root.width >= 102
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    readonly property real pct: root.session.totalCount > 0 ? (root.session.visibleCount * 100.0 / root.session.totalCount) : 0.0
                    visible: root.width >= 102
                    text: qsTr("Visible: %1 (%2%)").arg(root.session.visibleCount).arg(pct.toFixed(0))
                    textFormat: Text.PlainText
                    color: root.session.visibleCount === root.session.totalCount ? Theme.accentGreen : Theme.accentAmber
                    bold: root.isFiltered
                }

                Text {
                    visible: root.session.markedCount > 0
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: root.session.markedCount > 0
                    text: qsTr("Marked: %1").arg(root.session.markedCount)
                    textFormat: Text.PlainText
                    color: Theme.accentAmber
                    bold: true
                }

                Text {
                    visible: root.session.ignoredCount > 0
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: root.session.ignoredCount > 0
                    text: qsTr("Ignored: %1").arg(root.session.ignoredCount)
                    textFormat: Text.PlainText
                    color: Theme.textDim
                }

                Text {
                    visible: root.session.selectedFrame > 0 && root.width >= 130
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: root.session.selectedFrame > 0 && root.width >= 130
                    text: {
                        const sources = root.packetBytes.dataSources;
                        const frameLen = (sources && sources.length > 0) ? Number(sources[0].length) : root.packetBytes.byteCount;
                        return qsTr("Size: %1 B").arg(frameLen);
                    }
                    textFormat: Text.PlainText
                    color: Theme.textSecondary
                }

                Text {
                    visible: (root.telemetry.loadMs > 0 || root.telemetry.filterMs > 0) && root.width >= 144
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: (root.telemetry.loadMs > 0 || root.telemetry.filterMs > 0) && root.width >= 144
                    text: root.telemetry.filterMs > 0 ? qsTr("Filter: %1ms").arg(root.telemetry.filterMs) : qsTr("Load: %1ms").arg(root.telemetry.loadMs)
                    textFormat: Text.PlainText
                    color: Theme.textDim
                }
            }
        }

        Row {
            id: headerTrailingRow
            Layout.preferredWidth: headerTrailingRow.implicitWidth
            Layout.minimumWidth: headerTrailingRow.implicitWidth
            Layout.preferredHeight: 1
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
                visible: (root.liveCapture.capturing || root.session.totalCount > 0) && (root.width >= LayoutMetrics.headerFullWidth || (root.width >= LayoutMetrics.headerCompactWidth && !root.liveCapture.capturing))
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
                    if (root.session.progressActive) {
                        return root.session.progressCancellable ? qsTr("[%1% · Esc Cancel]").arg(root.session.progressPercent) : qsTr("[%1%]").arg(root.session.progressPercent);
                    }
                    if (root.liveCapture.capturing) {
                        return root.following ? qsTr("● Live") : qsTr("● Live (paused)");
                    }
                    if (root.liveCapture.captureStopped) {
                        return qsTr("[S] Resume  ❚❚ Stopped");
                    }
                    if (root.session.filter.length > 0) {
                        return qsTr("● Filtered");
                    }
                    if (root.session.totalCount > 0) {
                        return qsTr("● Ready");
                    }
                    return qsTr("[I] Interface");
                }
                textFormat: Text.PlainText
                color: {
                    if (root.session.progressActive) {
                        return Theme.accentAmber;
                    }
                    if (root.liveCapture.capturing) {
                        return root.following ? Theme.accentGreen : Theme.accentAmber;
                    }
                    if (root.liveCapture.captureStopped || root.session.busy) {
                        return Theme.accentAmber;
                    }
                    if (root.session.filter.length > 0) {
                        return Theme.accentCyan;
                    }
                    return Theme.accentGreen;
                }
                bold: true
            }
        }
    }
}
