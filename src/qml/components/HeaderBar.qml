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
    required property RunSessionController runSession

    readonly property bool isFiltered: root.session.totalCount > 0 && root.session.visibleCount !== root.session.totalCount

    function elideMiddle(text: string, maxCols: int): string {
        if (!text || text.length <= maxCols) {
            return text;
        }
        if (maxCols <= 3) {
            return text.slice(0, Math.max(0, maxCols));
        }
        const head = Math.max(1, Math.floor((maxCols - 1) / 2));
        const tail = Math.max(1, maxCols - 1 - head);
        return text.slice(0, head) + "…" + text.slice(text.length - tail);
    }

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
            id: leftInfoArea
            Layout.fillWidth: true
            Layout.preferredWidth: 0
            Layout.preferredHeight: 1
            clip: true

            readonly property string brandText: qsTr("ptyshark")
            readonly property string rawSourceText: {
                if (root.liveCapture.capturing) {
                    return root.liveCapture.captureInterface;
                }
                if (root.liveCapture.captureStopped) {
                    return qsTr("%1 (stopped)").arg(root.liveCapture.captureInterface);
                }
                if (root.session.filename.length > 0) {
                    return root.session.filename;
                }
                if (root.runSession.active && root.runSession.commandDisplay.length > 0) {
                    return root.runSession.commandDisplay;
                }
                return qsTr("idle");
            }
            readonly property string totalText: root.session.totalCount > 0 ? qsTr("Total: %1 pkts (%2)").arg(root.session.totalCount).arg(root.telemetry.totalBytesFormatted) : qsTr("Total: %1 pkts").arg(root.session.totalCount)
            readonly property string markedText: root.session.markedCount > 0 ? qsTr("Marked: %1").arg(root.session.markedCount) : ""
            readonly property string ignoredText: root.session.ignoredCount > 0 ? qsTr("Ignored: %1").arg(root.session.ignoredCount) : ""
            readonly property real visiblePct: root.session.totalCount > 0 ? (root.session.visibleCount * 100.0 / root.session.totalCount) : 0.0
            readonly property string visibleText: qsTr("Visible: %1 (%2%)").arg(root.session.visibleCount).arg(leftInfoArea.visiblePct.toFixed(0))
            readonly property string sizeText: root.session.selectedFrame > 0 ? qsTr("Size: %1 B").arg(root.packetBytes.frameByteCount) : ""
            readonly property int effectiveTlsCount: Math.max(root.session.tlsSecretCount, root.runSession.decryptedKeyCount)
            readonly property string tlsText: leftInfoArea.effectiveTlsCount > 0 ? qsTr("TLS: %1").arg(leftInfoArea.effectiveTlsCount) : ""
            readonly property string timingText: (root.telemetry.loadMs > 0 || root.telemetry.filterMs > 0) ? (root.telemetry.filterMs > 0 ? qsTr("Filter: %1ms").arg(root.telemetry.filterMs) : qsTr("Load: %1ms").arg(root.telemetry.loadMs)) : ""

            readonly property int maxSourceCols: {
                const reservedForTotal = 3 + leftInfoArea.totalText.length;
                const reservedForMarked = leftInfoArea.markedText.length > 0 ? (3 + leftInfoArea.markedText.length) : 0;
                const availForSource = leftInfoArea.width - leftInfoArea.brandText.length - 1 - reservedForTotal - reservedForMarked;
                return Math.max(12, availForSource);
            }
            readonly property string sourceText: root.elideMiddle(leftInfoArea.rawSourceText, leftInfoArea.maxSourceCols)

            readonly property int usedAfterSource: leftInfoArea.brandText.length + 1 + leftInfoArea.sourceText.length
            readonly property bool showTotal: (leftInfoArea.usedAfterSource + 3 + leftInfoArea.totalText.length) <= leftInfoArea.width
            readonly property int usedAfterTotal: leftInfoArea.usedAfterSource + (leftInfoArea.showTotal ? (3 + leftInfoArea.totalText.length) : 0)
            readonly property bool showMarked: leftInfoArea.markedText.length > 0 && (leftInfoArea.usedAfterTotal + 3 + leftInfoArea.markedText.length) <= leftInfoArea.width
            readonly property int usedAfterMarked: leftInfoArea.usedAfterTotal + (leftInfoArea.showMarked ? (3 + leftInfoArea.markedText.length) : 0)
            readonly property bool showIgnored: leftInfoArea.ignoredText.length > 0 && (leftInfoArea.usedAfterMarked + 3 + leftInfoArea.ignoredText.length) <= leftInfoArea.width
            readonly property int usedAfterIgnored: leftInfoArea.usedAfterMarked + (leftInfoArea.showIgnored ? (3 + leftInfoArea.ignoredText.length) : 0)
            readonly property bool showVisible: (leftInfoArea.usedAfterIgnored + 3 + leftInfoArea.visibleText.length) <= leftInfoArea.width
            readonly property int usedAfterVisible: leftInfoArea.usedAfterIgnored + (leftInfoArea.showVisible ? (3 + leftInfoArea.visibleText.length) : 0)
            readonly property bool showSize: leftInfoArea.sizeText.length > 0 && (leftInfoArea.usedAfterVisible + 3 + leftInfoArea.sizeText.length) <= leftInfoArea.width
            readonly property int usedAfterSize: leftInfoArea.usedAfterVisible + (leftInfoArea.showSize ? (3 + leftInfoArea.sizeText.length) : 0)
            readonly property bool showTls: leftInfoArea.tlsText.length > 0 && (leftInfoArea.usedAfterSize + 3 + leftInfoArea.tlsText.length) <= leftInfoArea.width
            readonly property int usedAfterTls: leftInfoArea.usedAfterSize + (leftInfoArea.showTls ? (3 + leftInfoArea.tlsText.length) : 0)
            readonly property bool showTiming: leftInfoArea.timingText.length > 0 && (leftInfoArea.usedAfterTls + 3 + leftInfoArea.timingText.length) <= leftInfoArea.width

            Row {
                anchors.fill: parent
                spacing: 1

                Text {
                    text: leftInfoArea.brandText
                    textFormat: Text.PlainText
                    color: Theme.title
                    bold: true
                }

                Text {
                    text: leftInfoArea.sourceText
                    textFormat: Text.PlainText
                    color: root.liveCapture.capturing ? Theme.accentGreen : Theme.accentCyan
                }

                Text {
                    visible: leftInfoArea.showTotal
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: leftInfoArea.showTotal
                    text: leftInfoArea.totalText
                    textFormat: Text.PlainText
                    color: Theme.textPrimary
                    bold: true
                }

                Text {
                    visible: leftInfoArea.showMarked
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: leftInfoArea.showMarked
                    text: leftInfoArea.markedText
                    textFormat: Text.PlainText
                    color: Theme.accentAmber
                    bold: true
                }

                Text {
                    visible: leftInfoArea.showIgnored
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: leftInfoArea.showIgnored
                    text: leftInfoArea.ignoredText
                    textFormat: Text.PlainText
                    color: Theme.textDim
                }

                Text {
                    visible: leftInfoArea.showVisible
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: leftInfoArea.showVisible
                    text: leftInfoArea.visibleText
                    textFormat: Text.PlainText
                    color: root.session.visibleCount === root.session.totalCount ? Theme.accentGreen : Theme.accentAmber
                    bold: root.isFiltered
                }

                Text {
                    visible: leftInfoArea.showSize
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: leftInfoArea.showSize
                    text: leftInfoArea.sizeText
                    textFormat: Text.PlainText
                    color: Theme.textSecondary
                }

                Text {
                    visible: leftInfoArea.showTls
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: leftInfoArea.showTls
                    text: leftInfoArea.tlsText
                    textFormat: Text.PlainText
                    color: Theme.accentGreen
                    bold: true
                }

                Text {
                    visible: leftInfoArea.showTiming
                    text: "·"
                    textFormat: Text.PlainText
                    color: Theme.divLine
                }

                Text {
                    visible: leftInfoArea.showTiming
                    text: leftInfoArea.timingText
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
                        return qsTr("● Live");
                    }
                    if (root.liveCapture.captureStopped) {
                        return qsTr("[S] Restart  ■ Stopped");
                    }
                    if (root.session.filter.length > 0) {
                        return qsTr("● Filtered");
                    }
                    if (root.session.totalCount > 0) {
                        return qsTr("● Ready");
                    }
                    if (root.runSession.active) {
                        if (root.runSession.running) {
                            return qsTr("● Running");
                        }
                        if (root.runSession.state === Ptyshark.RunState.Exited) {
                            return qsTr("[R] Re-run  ■ Exit %1").arg(root.runSession.exitCode);
                        }
                    }
                    return qsTr("[I] Interface");
                }
                textFormat: Text.PlainText
                color: {
                    if (root.session.progressActive) {
                        return Theme.accentAmber;
                    }
                    if (root.liveCapture.capturing) {
                        return Theme.accentGreen;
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
