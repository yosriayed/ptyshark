// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    required property CaptureController controller
    property int activeSection: 0 // 0 = Theme, 1 = Packet Coloring, 2 = Pane Layout

    readonly property var layoutPresets: [
        {
            id: Wstui.LayoutPreset.Auto,
            name: qsTr("Auto"),
            description: qsTr("Auto: Responsive default (wide side-by-side, narrow stacked).")
        },
        {
            id: Wstui.LayoutPreset.Stacked,
            name: qsTr("Stacked"),
            description: qsTr("Stacked: Three horizontal rows (Packet List, Details, Bytes).")
        },
        {
            id: Wstui.LayoutPreset.Columns,
            name: qsTr("Columns"),
            description: qsTr("Columns: Three vertical columns side-by-side (great for ultrawide).")
        },
        {
            id: Wstui.LayoutPreset.Tabbed,
            name: qsTr("Tabbed"),
            description: qsTr("Tabbed: Packet List on top with Details & Bytes tabbed below.")
        }
    ]

    readonly property var colorModes: [
        {
            id: Wstui.ColorMode.Dark,
            name: qsTr("Dark (Adapted)")
        },
        {
            id: Wstui.ColorMode.Text,
            name: qsTr("Text (Syntax)")
        },
        {
            id: Wstui.ColorMode.Classic,
            name: qsTr("Classic (GUI)")
        },
        {
            id: Wstui.ColorMode.Off,
            name: qsTr("Off (Plain)")
        }
    ]

    readonly property string layoutPresetName: {
        for (let i = 0; i < layoutPresets.length; ++i) {
            if (layoutPresets[i].id === root.controller.layoutPreset) {
                return layoutPresets[i].name;
            }
        }
        return qsTr("Custom");
    }

    readonly property string layoutPresetDescription: {
        for (let i = 0; i < layoutPresets.length; ++i) {
            if (layoutPresets[i].id === root.controller.layoutPreset) {
                return layoutPresets[i].description;
            }
        }
        return qsTr("Custom: Saved user layout (select Auto or press Alt+0 to reset).");
    }

    readonly property string colorModeDescription: {
        switch (root.controller.colorMode) {
        case Wstui.ColorMode.Dark:
            return qsTr("Dark: Subtle dark background tint + pastel text; alerts kept.");
        case Wstui.ColorMode.Text:
            return qsTr("Text: Protocol syntax highlighting; uncolored background.");
        case Wstui.ColorMode.Classic:
            return qsTr("Classic: Original 1:1 desktop Wireshark pastel fills.");
        case Wstui.ColorMode.Off:
            return qsTr("Off: Clean monochrome rows without protocol colors.");
        default:
            return "";
        }
    }

    signal layoutPresetSelected(int preset)

    function openPopup(): void {
        root.activeSection = 0;
        root.open();
    }

    function nextOption(): void {
        if (root.activeSection === 0) {
            root.controller.theme = Theme.nextThemeId();
        } else if (root.activeSection === 1) {
            root.controller.nextColorMode();
        } else {
            let idx = -1;
            for (let i = 0; i < root.layoutPresets.length; ++i) {
                if (root.layoutPresets[i].id === root.controller.layoutPreset) {
                    idx = i;
                    break;
                }
            }
            const nextIdx = (idx + 1) % root.layoutPresets.length;
            root.layoutPresetSelected(root.layoutPresets[nextIdx].id);
        }
    }

    function prevOption(): void {
        if (root.activeSection === 0) {
            root.controller.theme = Theme.prevThemeId();
        } else if (root.activeSection === 1) {
            root.controller.prevColorMode();
        } else {
            let idx = 0;
            for (let i = 0; i < root.layoutPresets.length; ++i) {
                if (root.layoutPresets[i].id === root.controller.layoutPreset) {
                    idx = i;
                    break;
                }
            }
            const prevIdx = (idx + root.layoutPresets.length - 1) % root.layoutPresets.length;
            root.layoutPresetSelected(root.layoutPresets[prevIdx].id);
        }
    }

    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 4 : 76, 76)
    height: Math.min(parent ? parent.height - 4 : 17, 17)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

    onClosed: {
        root.controller.flushSettings();
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_O || event.key === Qt.Key_F2) {
            root.close();
            event.accepted = true;
        } else if (event.key === Qt.Key_Up) {
            root.activeSection = (root.activeSection + 2) % 3;
            event.accepted = true;
        } else if (event.key === Qt.Key_Down || event.key === Qt.Key_Tab) {
            root.activeSection = (root.activeSection + 1) % 3;
            event.accepted = true;
        } else if (event.key === Qt.Key_Right || event.key === Qt.Key_Space) {
            root.nextOption();
            event.accepted = true;
        } else if (event.key === Qt.Key_Left) {
            root.prevOption();
            event.accepted = true;
        } else {
            // Modal key trap: consume all unhandled keys so nothing leaks to background panes
            event.accepted = true;
        }
    }

    Box {
        id: dialogBox
        anchors.fill: parent
        active: true
        color: Theme.bg
        heading: qsTr("Settings")
        headingColor: Theme.accentCyan
        badge: qsTr("[Live Preview]")
        badgeColor: Theme.accentGreen
        trailingTitle: qsTr("[Enter/Esc] Close")
        trailingTitleColor: Theme.accentAmber
        footerLeft: root.activeSection === 0 ? Theme.currentThemeDescription : (root.activeSection === 1 ? root.colorModeDescription : root.layoutPresetDescription)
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
                        text: qsTr("UI Theme:")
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
                        model: Theme.themes
                        delegate: Item {
                            id: themeDelegate
                            required property Base modelData

                            readonly property bool isCurrent: Theme.activeThemeId === themeDelegate.modelData.themeId

                            implicitWidth: themeDelegate.modelData.shortName.length + 4
                            implicitHeight: 1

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
                                    root.activeSection = 0;
                                    root.controller.theme = themeDelegate.modelData.themeId;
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
                        text: qsTr("Packet Coloring:")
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
                        model: root.colorModes
                        delegate: Item {
                            id: colorModeDelegate
                            required property var modelData

                            readonly property bool isCurrent: root.controller.colorMode === colorModeDelegate.modelData.id

                            width: colorModeDelegate.modelData.name.length + 3
                            height: 1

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
                                    root.activeSection = 1;
                                    root.controller.colorMode = colorModeDelegate.modelData.id;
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

            // Section 3: Pane Layout Preset
            Column {
                width: parent.width
                spacing: 1

                Row {
                    spacing: 1
                    Text {
                        text: root.activeSection === 2 ? "▶ " : "  "
                        textFormat: Text.PlainText
                        color: root.activeSection === 2 ? Theme.hiFg : Theme.textDim
                        bold: true
                    }
                    Text {
                        text: qsTr("Pane Layout:")
                        textFormat: Text.PlainText
                        color: root.activeSection === 2 ? Theme.hiFg : Theme.title
                        bold: root.activeSection === 2
                    }
                    Text {
                        text: "  < " + root.layoutPresetName + " >"
                        textFormat: Text.PlainText
                        color: Theme.accentAmber
                        bold: true
                    }
                }

                Row {
                    leftPadding: 2
                    spacing: 2
                    Repeater {
                        model: root.layoutPresets
                        delegate: Item {
                            id: layoutPresetDelegate
                            required property var modelData

                            readonly property bool isCurrent: root.controller.layoutPreset === layoutPresetDelegate.modelData.id

                            width: layoutPresetDelegate.modelData.name.length + 4
                            height: 1

                            Rectangle {
                                anchors.fill: parent
                                color: layoutPresetDelegate.isCurrent ? Theme.selectedBg : "transparent"
                            }
                            Text {
                                anchors.centerIn: parent
                                text: (layoutPresetDelegate.isCurrent ? "● " : "○ ") + layoutPresetDelegate.modelData.name
                                textFormat: Text.PlainText
                                color: layoutPresetDelegate.isCurrent ? Theme.selectedFg : Theme.textDim
                                bold: layoutPresetDelegate.isCurrent
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: {
                                    root.activeSection = 2;
                                    root.layoutPresetSelected(layoutPresetDelegate.modelData.id);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
