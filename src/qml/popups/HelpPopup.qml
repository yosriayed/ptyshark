// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    property int scrollRow: 0

    readonly property var helpRows: [
        {
            isHeader: true,
            key: "",
            desc: qsTr("Navigation & Panes")
        },
        {
            isHeader: false,
            key: "Tab / Shift+Tab",
            desc: qsTr("Cycle focus across visible panes")
        },
        {
            isHeader: false,
            key: "1 / 2 / 3",
            desc: qsTr("Collapse/restore Packet List, Details, or Bytes pane")
        },
        {
            isHeader: false,
            key: "Z / Alt+Z",
            desc: qsTr("Zoom (maximize) or restore active pane")
        },
        {
            isHeader: false,
            key: "Y / Ctrl+C",
            desc: qsTr("Copy active selection (summary, field, hex, stream)")
        },
        {
            isHeader: false,
            key: "O / F2",
            desc: qsTr("Open Theme, Coloring, and Layout Settings")
        },
        {
            isHeader: false,
            key: "? / Q",
            desc: qsTr("Toggle this Help overlay / Quit wstui")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Dock & Layout")
        },
        {
            isHeader: false,
            key: "Alt+Arrows",
            desc: qsTr("Move focus to neighboring pane")
        },
        {
            isHeader: false,
            key: "Alt+Shift+Arrows",
            desc: qsTr("Swap active pane with neighbor")
        },
        {
            isHeader: false,
            key: "Alt+[ / Alt+]",
            desc: qsTr("Cycle tabs inside a tabbed pane group")
        },
        {
            isHeader: false,
            key: "Alt+R",
            desc: qsTr("Keyboard resize mode (Arrows/HJKL, Enter/Esc done)")
        },
        {
            isHeader: false,
            key: "Alt+= / Alt+0",
            desc: qsTr("Balance split ratios / Reset layout to Auto")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Display Filter, Find & Go To")
        },
        {
            isHeader: false,
            key: "/",
            desc: qsTr("Focus Display Filter bar (validation & autocomplete)")
        },
        {
            isHeader: false,
            key: "↑↓ / Ctrl+P,N",
            desc: qsTr("Recall Display Filter history in Filter Bar")
        },
        {
            isHeader: false,
            key: "C / Esc",
            desc: qsTr("Clear active display filter")
        },
        {
            isHeader: false,
            key: "Ctrl+F",
            desc: qsTr("Open Find Packet bar (Filter / String / Hex)")
        },
        {
            isHeader: false,
            key: "n / N",
            desc: qsTr("Jump to next / previous Find match")
        },
        {
            isHeader: false,
            key: "Ctrl+G / :",
            desc: qsTr("Go to Frame #")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Packet Details & Multi-Buffer Bytes")
        },
        {
            isHeader: false,
            key: "A / Enter / R-Click",
            desc: qsTr("Field Actions (Apply/Prepare Filter, Copy Expr/Value)")
        },
        {
            isHeader: false,
            key: "[ / ]",
            desc: qsTr("Switch Packet Bytes tab (Packet/Decompressed)")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Follow Stream")
        },
        {
            isHeader: false,
            key: "Right / Shift+Right",
            desc: qsTr("Filter by packet stream / Open Follow Stream dialog")
        },
        {
            isHeader: false,
            key: "P / D / H",
            desc: qsTr("Cycle Protocol (HTTP/TLS/TCP) / Direction / ASCII-Hex")
        },
        {
            isHeader: false,
            key: "/  then  n / N",
            desc: qsTr("Search inside stream and step matches")
        },
        {
            isHeader: false,
            key: "J / Double-Click",
            desc: qsTr("Jump to stream line's underlying packet #")
        },
        {
            isHeader: false,
            key: "← / → / Enter",
            desc: qsTr("Prev/Next stream / Apply stream filter and close")
        },
        {
            isHeader: true,
            key: "",
            desc: qsTr("Capture & Files")
        },
        {
            isHeader: false,
            key: "Ctrl+O",
            desc: qsTr("Open capture file / Recent files")
        },
        {
            isHeader: false,
            key: "Ctrl+S / W",
            desc: qsTr("Save all packets or Export displayed packets")
        },
        {
            isHeader: false,
            key: "I / S / Ctrl+E",
            desc: qsTr("Interface picker / Start, stop, or restart live capture")
        },
        {
            isHeader: false,
            key: "F / G",
            desc: qsTr("Toggle live auto-scroll / Jump to newest packet")
        }
    ]

    function maxScrollOffset(): int {
        return Math.max(0, root.helpRows.length - Math.max(1, helpListView.height));
    }

    function openHelp(): void {
        root.scrollRow = 0;
        helpListView.currentIndex = 0;
        helpListView.contentY = 0;
        root.open();
    }

    function moveScroll(delta: int): void {
        const nextY = Math.max(0, Math.min(root.maxScrollOffset(), helpListView.contentY + delta));
        helpListView.contentY = nextY;
        root.scrollRow = nextY;
        helpListView.currentIndex = nextY;
    }

    anchors.centerIn: parent
    width: Math.min(parent ? Math.max(52, parent.width - 6) : 76, 84)
    height: Math.min(parent ? Math.max(14, parent.height - 4) : 24, 30)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

    Keys.onPressed: event => {
        const pageStep = Math.max(1, helpListView.height - 2);
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Question || event.key === Qt.Key_Q) {
            root.close();
        } else if (event.key === Qt.Key_Up || event.key === Qt.Key_K) {
            root.moveScroll(-1);
        } else if (event.key === Qt.Key_Down || event.key === Qt.Key_J) {
            root.moveScroll(1);
        } else if (event.key === Qt.Key_PageUp) {
            root.moveScroll(-pageStep);
        } else if (event.key === Qt.Key_PageDown) {
            root.moveScroll(pageStep);
        } else if (event.key === Qt.Key_Home) {
            root.moveScroll(-root.helpRows.length);
        } else if (event.key === Qt.Key_End) {
            root.moveScroll(root.helpRows.length);
        }
        event.accepted = true;
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.bg
        border.style: Border.Rounded
        border.color: Theme.borderFocus

        Item {
            anchors.fill: parent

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

                Text {
                    Layout.fillWidth: true
                    text: qsTr("Wireshark TUI — Keyboard Shortcuts & Help")
                    textFormat: Text.PlainText
                    color: Theme.title
                    bold: true
                }

                Text {
                    text: qsTr("[?/Esc] Close")
                    textFormat: Text.PlainText
                    color: Theme.accentAmber
                    bold: true

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.close()
                    }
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

                Text {
                    Layout.fillWidth: true
                    text: qsTr("↑↓ / PgUp / PgDn: Scroll")
                    textFormat: Text.PlainText
                    color: Theme.textDim
                }

                Text {
                    text: {
                        const first = Math.min(root.helpRows.length, helpListView.contentY + 1);
                        const last = Math.min(root.helpRows.length, helpListView.contentY + Math.max(1, helpListView.height));
                        return qsTr("%1–%2/%3").arg(first).arg(last).arg(root.helpRows.length);
                    }
                    textFormat: Text.PlainText
                    color: Theme.hiFg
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

            ListView {
                id: helpListView
                objectName: "helpListView"
                anchors {
                    left: parent.left
                    right: parent.right
                    top: topDivider.bottom
                    bottom: bottomDivider.top
                }
                rightPadding: 1
                clip: true
                focusPolicy: Qt.NoFocus
                model: root.helpRows
                currentIndex: root.scrollRow

                delegate: Item {
                    id: helpRowDelegate
                    required property int index
                    required property var modelData
                    readonly property bool isHeader: Boolean(helpRowDelegate.modelData.isHeader)

                    width: Math.max(1, helpListView.width - helpListView.rightPadding)
                    height: 1

                    RowLayout {
                        anchors {
                            fill: parent
                            leftMargin: 2
                            rightMargin: 2
                        }
                        spacing: 2

                        Text {
                            visible: helpRowDelegate.isHeader
                            Layout.fillWidth: true
                            text: "── " + helpRowDelegate.modelData.desc + " ──"
                            textFormat: Text.PlainText
                            color: Theme.accentCyan
                            bold: true
                        }

                        Text {
                            visible: !helpRowDelegate.isHeader
                            Layout.preferredWidth: 20
                            Layout.minimumWidth: 20
                            clip: true
                            text: helpRowDelegate.modelData.key
                            textFormat: Text.PlainText
                            color: Theme.accentAmber
                            bold: true
                        }

                        Text {
                            visible: !helpRowDelegate.isHeader
                            Layout.fillWidth: true
                            Layout.preferredWidth: 0
                            clip: true
                            text: helpRowDelegate.modelData.desc
                            textFormat: Text.PlainText
                            color: Theme.textPrimary
                        }
                    }
                }
            }
        }
    }
}
