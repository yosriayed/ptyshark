// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    required property SettingsStore settings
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
            if (layoutPresets[i].id === root.settings.layoutPreset) {
                return layoutPresets[i].name;
            }
        }
        return qsTr("Custom");
    }

    readonly property string layoutPresetDescription: {
        for (let i = 0; i < layoutPresets.length; ++i) {
            if (layoutPresets[i].id === root.settings.layoutPreset) {
                return layoutPresets[i].description;
            }
        }
        return qsTr("Custom: Saved user layout (select Auto or press Alt+0 to reset).");
    }

    readonly property string colorModeDescription: {
        switch (root.settings.colorMode) {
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
            root.settings.theme = Theme.nextThemeId();
        } else if (root.activeSection === 1) {
            root.settings.nextColorMode();
        } else {
            let idx = -1;
            for (let i = 0; i < root.layoutPresets.length; ++i) {
                if (root.layoutPresets[i].id === root.settings.layoutPreset) {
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
            root.settings.theme = Theme.prevThemeId();
        } else if (root.activeSection === 1) {
            root.settings.prevColorMode();
        } else {
            let idx = 0;
            for (let i = 0; i < root.layoutPresets.length; ++i) {
                if (root.layoutPresets[i].id === root.settings.layoutPreset) {
                    idx = i;
                    break;
                }
            }
            const prevIdx = (idx + root.layoutPresets.length - 1) % root.layoutPresets.length;
            root.layoutPresetSelected(root.layoutPresets[prevIdx].id);
        }
    }

    component SectionHeader: Row {
        id: headerRow
        property bool active: false
        property string title: ""
        property string currentLabel: ""
        property color accentColor: Theme.accentCyan

        spacing: 1

        Text {
            text: headerRow.active ? "▶ " : "  "
            textFormat: Text.PlainText
            color: headerRow.active ? Theme.hiFg : Theme.textDim
            bold: true
        }
        Text {
            text: headerRow.title
            textFormat: Text.PlainText
            color: headerRow.active ? Theme.hiFg : Theme.title
            bold: headerRow.active
        }
        Text {
            text: "  < " + headerRow.currentLabel + " >"
            textFormat: Text.PlainText
            color: headerRow.accentColor
            bold: true
        }
    }

    component OptionPill: Item {
        id: pill
        property string label: ""
        property bool selected: false
        property int horizontalPad: 4

        signal chosen

        implicitWidth: pill.label.length + pill.horizontalPad
        implicitHeight: 1
        width: implicitWidth
        height: 1

        Rectangle {
            anchors.fill: parent
            color: pill.selected ? Theme.selectedBg : "transparent"
        }
        Text {
            anchors.centerIn: parent
            text: (pill.selected ? "● " : "○ ") + pill.label
            textFormat: Text.PlainText
            color: pill.selected ? Theme.selectedFg : Theme.textDim
            bold: pill.selected
        }
        MouseArea {
            anchors.fill: parent
            onClicked: pill.chosen()
        }
    }

    component SectionDivider: Text {
        width: parent ? parent.width : 1
        text: "─".repeat(Math.max(1, width))
        textFormat: Text.PlainText
        color: Theme.divLine
    }

    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 4 : 76, 76)
    height: Math.min(parent ? parent.height - 4 : 17, 17)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

    onClosed: {
        root.settings.flush();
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

                SectionHeader {
                    active: root.activeSection === 0
                    title: qsTr("UI Theme:")
                    currentLabel: Theme.currentThemeName
                    accentColor: Theme.accentCyan
                }

                Row {
                    leftPadding: 2
                    spacing: 2
                    Repeater {
                        model: Theme.themes.length
                        delegate: OptionPill {
                            id: themeDelegate
                            required property int index
                            readonly property Base themeItem: Theme.themes[themeDelegate.index]

                            label: themeDelegate.themeItem.shortName
                            selected: Theme.activeThemeId === themeDelegate.themeItem.themeId
                            horizontalPad: 4
                            onChosen: {
                                root.activeSection = 0;
                                root.settings.theme = themeDelegate.themeItem.themeId;
                            }
                        }
                    }
                }
            }

            SectionDivider {}

            // Section 2: Packet List Color Scheme
            Column {
                width: parent.width
                spacing: 1

                SectionHeader {
                    active: root.activeSection === 1
                    title: qsTr("Packet Coloring:")
                    currentLabel: root.settings.colorModeName
                    accentColor: Theme.accentGreen
                }

                Row {
                    leftPadding: 2
                    spacing: 1
                    Repeater {
                        model: root.colorModes
                        delegate: OptionPill {
                            id: colorModeDelegate
                            required property var modelData

                            label: colorModeDelegate.modelData.name
                            selected: root.settings.colorMode === colorModeDelegate.modelData.id
                            horizontalPad: 3
                            onChosen: {
                                root.activeSection = 1;
                                root.settings.colorMode = colorModeDelegate.modelData.id;
                            }
                        }
                    }
                }
            }

            SectionDivider {}

            // Section 3: Pane Layout Preset
            Column {
                width: parent.width
                spacing: 1

                SectionHeader {
                    active: root.activeSection === 2
                    title: qsTr("Pane Layout:")
                    currentLabel: root.layoutPresetName
                    accentColor: Theme.accentAmber
                }

                Row {
                    leftPadding: 2
                    spacing: 2
                    Repeater {
                        model: root.layoutPresets
                        delegate: OptionPill {
                            id: layoutPresetDelegate
                            required property var modelData

                            label: layoutPresetDelegate.modelData.name
                            selected: root.settings.layoutPreset === layoutPresetDelegate.modelData.id
                            horizontalPad: 4
                            onChosen: {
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
