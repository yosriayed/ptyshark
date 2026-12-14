// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

ColumnLayout {
    id: root

    required property SettingsStore settings
    required property int activeSection
    required property int focusPane
    required property var colorModes
    required property var layoutPresets
    required property string activeDescription

    signal themeSelected(int themeId)
    signal colorModeSelected(int colorModeId)
    signal layoutPresetChosen(int presetId)

    component OptionRow: Item {
        id: optRow
        property string label: ""
        property string detail: ""
        property bool selected: false
        property bool paneFocused: false

        readonly property bool isHighlighted: optRow.selected && optRow.paneFocused

        signal chosen

        width: parent ? parent.width : 46
        height: 1

        Rectangle {
            anchors.fill: parent
            color: optRow.isHighlighted ? Theme.selectedBg : "transparent"
        }

        RowLayout {
            anchors.fill: parent
            spacing: 1

            Text {
                text: optRow.isHighlighted ? "▸ ●" : (optRow.selected ? "  ●" : "  ○")
                textFormat: Text.PlainText
                color: optRow.isHighlighted ? Theme.selectedFg : (optRow.selected ? Theme.accentCyan : Theme.textDim)
                bold: optRow.selected
                Layout.preferredWidth: 3
                Layout.minimumWidth: 3
            }

            Text {
                text: optRow.label
                textFormat: Text.PlainText
                color: optRow.isHighlighted ? Theme.selectedFg : (optRow.selected ? Theme.title : Theme.textPrimary)
                bold: optRow.selected
                Layout.preferredWidth: 18
                Layout.minimumWidth: 18
                clip: true
            }

            Text {
                visible: optRow.detail.length > 0
                text: optRow.detail
                textFormat: Text.PlainText
                color: optRow.isHighlighted ? Theme.selectedFg : Theme.textDim
                Layout.fillWidth: true
                clip: true
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: optRow.chosen()
        }
    }

    leftPadding: 2
    rightPadding: 2
    spacing: 0

    Text {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        text: root.activeSection === 0 ? qsTr("UI Theme") : (root.activeSection === 1 ? qsTr("Packet Coloring") : qsTr("Pane Layout"))
        textFormat: Text.PlainText
        color: Theme.title
        bold: true
    }

    Text {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        text: root.activeSection === 0 ? qsTr("Controls surfaces, borders, and accents.") : (root.activeSection === 1 ? qsTr("How dissector rules color packet list rows.") : qsTr("Arrange Packet List, Details, and Bytes panes."))
        textFormat: Text.PlainText
        color: Theme.textDim
        clip: true
    }

    Item {
        Layout.preferredHeight: 1
        Layout.fillWidth: true
    }

    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: 5
        clip: true

        // Category 0: UI Themes with inline palette swatches
        Column {
            visible: root.activeSection === 0
            anchors.fill: parent
            spacing: 0

            Repeater {
                model: Theme.themes.length
                delegate: Item {
                    id: themeRow
                    required property int index
                    readonly property Base themeItem: Theme.themes[themeRow.index]
                    readonly property bool selected: Theme.activeThemeId === themeRow.themeItem.themeId
                    readonly property bool highlighted: themeRow.selected && root.focusPane === 1

                    width: parent ? parent.width : 46
                    height: 1

                    Rectangle {
                        anchors.fill: parent
                        color: themeRow.highlighted ? Theme.selectedBg : "transparent"
                    }

                    RowLayout {
                        anchors.fill: parent
                        spacing: 1

                        Text {
                            text: themeRow.highlighted ? "▸ ●" : (themeRow.selected ? "  ●" : "  ○")
                            textFormat: Text.PlainText
                            color: themeRow.highlighted ? Theme.selectedFg : (themeRow.selected ? Theme.accentCyan : Theme.textDim)
                            bold: themeRow.selected
                            Layout.preferredWidth: 3
                            Layout.minimumWidth: 3
                        }

                        Text {
                            text: themeRow.themeItem.name
                            textFormat: Text.PlainText
                            color: themeRow.highlighted ? Theme.selectedFg : (themeRow.selected ? Theme.title : Theme.textPrimary)
                            bold: themeRow.selected
                            Layout.fillWidth: true
                            clip: true
                        }

                        Row {
                            spacing: 1

                            Text {
                                text: "██"
                                textFormat: Text.PlainText
                                color: themeRow.themeItem.selectedBg
                            }
                            Text {
                                text: "██"
                                textFormat: Text.PlainText
                                color: themeRow.themeItem.accentCyan
                            }
                            Text {
                                text: "██"
                                textFormat: Text.PlainText
                                color: themeRow.themeItem.accentGreen
                            }
                            Text {
                                text: "██"
                                textFormat: Text.PlainText
                                color: themeRow.themeItem.accentAmber
                            }
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.themeSelected(themeRow.themeItem.themeId)
                    }
                }
            }
        }

        // Category 1: Packet Coloring modes
        Column {
            visible: root.activeSection === 1
            anchors.fill: parent
            spacing: 0

            Repeater {
                model: root.colorModes
                delegate: OptionRow {
                    id: colorRow
                    required property var modelData

                    label: colorRow.modelData.name
                    detail: colorRow.modelData.tagline
                    selected: root.settings.colorMode === colorRow.modelData.id
                    paneFocused: root.focusPane === 1
                    onChosen: root.colorModeSelected(colorRow.modelData.id)
                }
            }
        }

        // Category 2: Pane Layout presets
        Column {
            visible: root.activeSection === 2
            anchors.fill: parent
            spacing: 0

            Repeater {
                model: root.layoutPresets
                delegate: OptionRow {
                    id: layoutRow
                    required property var modelData

                    label: layoutRow.modelData.name
                    detail: layoutRow.modelData.tagline
                    selected: root.settings.layoutPreset === layoutRow.modelData.id
                    paneFocused: root.focusPane === 1
                    onChosen: root.layoutPresetChosen(layoutRow.modelData.id)
                }
            }
        }
    }

    Item {
        Layout.fillHeight: true
        Layout.fillWidth: true
    }

    Text {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        text: root.activeDescription
        textFormat: Text.PlainText
        color: Theme.textSecondary
        clip: true
    }
}
