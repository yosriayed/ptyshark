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
            text: "Wireshark TUI"
            textFormat: Text.PlainText
            color: Theme.title
        }

        Text {
            text: {
                if (root.controller.capturing) return root.controller.captureInterface
                if (root.controller.captureStopped) return root.controller.captureInterface + " (stopped)"
                if (root.controller.filename.length > 0) return root.controller.filename
                return "idle"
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
                    return root.following ? "[● Live]" : "[● Live (paused)]"
                }
                if (root.controller.captureStopped) {
                    return "[S] Resume  [❚❚ Stopped]"
                }
                if (root.controller.totalCount > 0) {
                    return "[● Ready]"
                }
                return "[I] Interface"
            }
            textFormat: Text.PlainText
            color: {
                if (root.controller.capturing) {
                    return root.following ? Theme.accentGreen : Theme.accentAmber
                }
                if (root.controller.captureStopped || root.controller.busy) {
                    return Theme.accentAmber
                }
                if (root.controller.filter.length > 0) {
                    return Theme.accentCyan
                }
                return Theme.accentGreen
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
            text: "Total: " + root.controller.totalCount + " pkts" + (root.controller.totalCount > 0 ? (" (" + root.controller.totalBytesFormatted + ")") : "")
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
            readonly property real pct: root.controller.totalCount > 0
                ? (root.controller.visibleCount * 100.0 / root.controller.totalCount)
                : 0.0
            text: "Visible: " + root.controller.visibleCount + " (" + pct.toFixed(0) + "%)"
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
            text: "Selected: Frame " + (root.controller.selectedFrame > 0 ? ("#" + root.controller.selectedFrame) : "-")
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
            text: "Size: " + root.controller.byteCount + " B"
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
            text: root.controller.filterMs > 0 ? ("Filter: " + root.controller.filterMs + "ms") : ("Load: " + root.controller.loadMs + "ms")
            textFormat: Text.PlainText
            color: Theme.textDim
        }
    }
}
