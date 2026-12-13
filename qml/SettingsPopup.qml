// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    required property CaptureController controller
    property int activeSection: 0 // 0 = Theme, 1 = Packet Coloring

    readonly property string colorModeDescription: {
        switch (root.controller.colorMode) {
        case 0: return "Dark: Subtle dark background tint + pastel text; alerts kept."
        case 1: return "Text: Protocol syntax highlighting; uncolored background."
        case 2: return "Classic: Original 1:1 desktop Wireshark pastel fills."
        case 3: return "Off: Clean monochrome rows without protocol colors."
        default: return ""
        }
    }

    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 4 : 76, 76)
    height: Math.min(parent ? parent.height - 4 : 13, 13)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

    function openPopup() {
        root.activeSection = 0
        root.open()
    }

    function nextOption() {
        if (root.activeSection === 0) {
            Theme.nextTheme()
            root.controller.theme = Theme.currentTheme
        } else {
            root.controller.nextColorMode()
        }
    }

    function prevOption() {
        if (root.activeSection === 0) {
            Theme.prevTheme()
            root.controller.theme = Theme.currentTheme
        } else {
            let mode = root.controller.colorMode
            let prev = (mode + 3) % 4
            root.controller.setColorMode(prev)
        }
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_O || event.key === Qt.Key_F2) {
            root.close()
            event.accepted = true
        } else if (event.key === Qt.Key_Up) {
            root.activeSection = (root.activeSection === 0) ? 1 : 0
            event.accepted = true
        } else if (event.key === Qt.Key_Down || event.key === Qt.Key_Tab) {
            root.activeSection = (root.activeSection === 0) ? 1 : 0
            event.accepted = true
        } else if (event.key === Qt.Key_Right) {
            root.nextOption()
            event.accepted = true
        } else if (event.key === Qt.Key_Left) {
            root.prevOption()
            event.accepted = true
        } else if (event.key === Qt.Key_Space) {
            root.nextOption()
            event.accepted = true
        } else {
            // Modal key trap: consume all unhandled keys so nothing leaks to background panes
            event.accepted = true
        }
    }

    Box {
        id: dialogBox
        anchors.fill: parent
        active: true
        color: Theme.bg
        heading: "Settings"
        headingColor: Theme.accentCyan
        badge: "[Live Preview]"
        badgeColor: Theme.accentGreen
        trailingTitle: "[Enter/Esc] Close"
        trailingTitleColor: Theme.accentAmber
        footerLeft: root.activeSection === 0 ? Theme.currentThemeDescription : root.colorModeDescription
        footerLeftColor: Theme.accentGreen

        Column {
            anchors {
                fill: parent
                leftMargin: 1
                rightMargin: 1
            }
            spacing: 1

            // Section 1: UI Theme
            Column {
                width: parent.width
                spacing: 1

                Row {
                    spacing: 1
                    Text {
                        text: root.activeSection === 0 ? "▶ " : "  "
                        textFormat: Text.PlainText
                        color: root.activeSection === 0 ? Theme.hiFg : Theme.textDim
                        bold: true
                    }
                    Text {
                        text: "UI Theme:"
                        textFormat: Text.PlainText
                        color: root.activeSection === 0 ? Theme.hiFg : Theme.title
                        bold: root.activeSection === 0
                    }
                    Text {
                        text: "  < " + Theme.currentThemeName + " >"
                        textFormat: Text.PlainText
                        color: Theme.accentCyan
                        bold: true
                    }
                }

                GridLayout {
                    leftPadding: 2
                    columns: 4
                    columnSpacing: 2
                    rowSpacing: 0
                    Repeater {
                        model: Theme.themeModels
                        delegate: Item {
                            id: themeDelegate
                            required property var modelData
                            implicitWidth: themeDelegate.modelData.shortName.length + 4
                            implicitHeight: 1

                            readonly property bool isCurrent: Theme.activeThemeId === themeDelegate.modelData.themeId

                            Rectangle {
                                anchors.fill: parent
                                color: themeDelegate.isCurrent ? Theme.selectedBg : "transparent"
                            }
                            Text {
                                anchors.centerIn: parent
                                text: (themeDelegate.isCurrent ? "● " : "○ ") + themeDelegate.modelData.shortName
                                textFormat: Text.PlainText
                                color: themeDelegate.isCurrent ? Theme.selectedFg : Theme.textDim
                                bold: themeDelegate.isCurrent
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    root.activeSection = 0
                                    Theme.currentTheme = themeDelegate.modelData.themeId
                                    root.controller.theme = themeDelegate.modelData.themeId
                                }
                            }
                        }
                    }
                }
            }

            // Divider line
            Text {
                width: parent.width
                text: "─".repeat(Math.max(1, width))
                textFormat: Text.PlainText
                color: Theme.divLine
            }

            // Section 2: Packet List Color Scheme
            Column {
                width: parent.width
                spacing: 1

                Row {
                    spacing: 1
                    Text {
                        text: root.activeSection === 1 ? "▶ " : "  "
                        textFormat: Text.PlainText
                        color: root.activeSection === 1 ? Theme.hiFg : Theme.textDim
                        bold: true
                    }
                    Text {
                        text: "Packet Coloring:"
                        textFormat: Text.PlainText
                        color: root.activeSection === 1 ? Theme.hiFg : Theme.title
                        bold: root.activeSection === 1
                    }
                    Text {
                        text: "  < " + root.controller.colorModeName + " >"
                        textFormat: Text.PlainText
                        color: Theme.accentGreen
                        bold: true
                    }
                }

                Row {
                    leftPadding: 2
                    spacing: 1
                    Repeater {
                        model: [
                            { id: 0, name: "Dark (Adapted)" },
                            { id: 1, name: "Text (Syntax)" },
                            { id: 2, name: "Classic (GUI)" },
                            { id: 3, name: "Off (Plain)" }
                        ]
                        delegate: Item {
                            id: colorModeDelegate
                            required property var modelData
                            width: colorModeDelegate.modelData.name.length + 3
                            height: 1

                            readonly property bool isCurrent: root.controller.colorMode === colorModeDelegate.modelData.id

                            Rectangle {
                                anchors.fill: parent
                                color: colorModeDelegate.isCurrent ? Theme.selectedBg : "transparent"
                            }
                            Text {
                                anchors.centerIn: parent
                                text: (colorModeDelegate.isCurrent ? "● " : "○ ") + colorModeDelegate.modelData.name
                                textFormat: Text.PlainText
                                color: colorModeDelegate.isCurrent ? Theme.selectedFg : Theme.textDim
                                bold: colorModeDelegate.isCurrent
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    root.activeSection = 1
                                    root.controller.setColorMode(colorModeDelegate.modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
