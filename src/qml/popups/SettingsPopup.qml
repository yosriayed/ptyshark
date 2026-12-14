// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Popup {
    id: root

    required property SettingsStore settings
    property int activeSection: 0 // 0 = Theme, 1 = Packet Coloring, 2 = Pane Layout
    property int focusPane: 0 // 0 = Categories rail, 1 = Options list

    readonly property var layoutPresets: [
        {
            id: Wstui.LayoutPreset.Auto,
            name: qsTr("Auto"),
            tagline: qsTr("Responsive split"),
            description: qsTr("Wide side-by-side bottom panes; narrow stacked.")
        },
        {
            id: Wstui.LayoutPreset.Stacked,
            name: qsTr("Stacked"),
            tagline: qsTr("3 horizontal rows"),
            description: qsTr("Packet List, Details, and Bytes in 3 rows.")
        },
        {
            id: Wstui.LayoutPreset.Columns,
            name: qsTr("Columns"),
            tagline: qsTr("3 vertical columns"),
            description: qsTr("Three vertical panes for ultrawide terminals.")
        },
        {
            id: Wstui.LayoutPreset.Tabbed,
            name: qsTr("Tabbed"),
            tagline: qsTr("List + tabbed bottom"),
            description: qsTr("Packet List on top; Details & Bytes tabbed.")
        }
    ]

    readonly property var colorModes: [
        {
            id: Wstui.ColorMode.Auto,
            name: qsTr("Auto (Match Theme)"),
            tagline: qsTr("Follows active UI theme"),
            description: qsTr("Dark on WS Dark, Classic on Light, ANSI on Term.")
        },
        {
            id: Wstui.ColorMode.Dark,
            name: qsTr("Dark (Adapted)"),
            tagline: qsTr("Tinted rows, pastel text"),
            description: qsTr("Dark row tints with pastel text; alerts kept.")
        },
        {
            id: Wstui.ColorMode.Text,
            name: qsTr("Text (Syntax)"),
            tagline: qsTr("Colored text, clean bg"),
            description: qsTr("Theme-aware syntax colors on a clean background.")
        },
        {
            id: Wstui.ColorMode.Classic,
            name: qsTr("Classic (GUI)"),
            tagline: qsTr("1:1 desktop pastel fills"),
            description: qsTr("Original 1:1 desktop Wireshark pastel fills.")
        },
        {
            id: Wstui.ColorMode.Off,
            name: qsTr("Off (Plain)"),
            tagline: qsTr("Monochrome rows"),
            description: qsTr("Clean monochrome rows without protocol colors.")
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

    readonly property string activeDescription: {
        if (root.activeSection === 0) {
            if (Theme.activeThemeId === Wstui.ThemeId.WiresharkDark) {
                return qsTr("Deep navy dark theme with crisp blue accents.");
            }
            if (Theme.activeThemeId === Wstui.ThemeId.WiresharkLight) {
                return qsTr("High-contrast light theme for bright terminals.");
            }
            return qsTr("Adapts to your native terminal bg and palette.");
        }
        if (root.activeSection === 1) {
            for (let i = 0; i < colorModes.length; ++i) {
                if (colorModes[i].id === root.settings.colorMode) {
                    return colorModes[i].description;
                }
            }
            return "";
        }
        for (let i = 0; i < layoutPresets.length; ++i) {
            if (layoutPresets[i].id === root.settings.layoutPreset) {
                return layoutPresets[i].description;
            }
        }
        return qsTr("Custom layout saved. Pick a preset or press R.");
    }

    readonly property string activeThemeShortName: {
        for (let i = 0; i < Theme.themes.length; ++i) {
            if (Theme.themes[i].themeId === Theme.activeThemeId) {
                return Theme.themes[i].shortName;
            }
        }
        return Theme.currentThemeName;
    }

    signal layoutPresetSelected(int preset)

    function openPopup(): void {
        root.activeSection = 0;
        root.focusPane = 0;
        root.open();
    }

    function resetDefaults(): void {
        root.settings.theme = Wstui.ThemeId.WiresharkDark;
        root.settings.colorMode = Wstui.ColorMode.Auto;
        root.layoutPresetSelected(Wstui.LayoutPreset.Auto);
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

    component CategoryItem: Item {
        id: catItem
        property string title: ""
        property string valueText: ""
        property bool selected: false
        property bool focused: false

        signal activated

        implicitWidth: 19
        implicitHeight: 2
        width: parent ? parent.width : 19
        height: 2

        Rectangle {
            anchors.fill: parent
            color: (catItem.selected && catItem.focused) ? Theme.selectedBg : "transparent"
        }

        Column {
            anchors.fill: parent
            spacing: 0

            Row {
                width: parent.width
                height: 1
                spacing: 0

                Text {
                    text: catItem.selected ? "▌" : " "
                    textFormat: Text.PlainText
                    color: (catItem.selected && catItem.focused) ? Theme.selectedFg : (catItem.selected ? Theme.accentCyan : Theme.divLine)
                }
                Text {
                    text: (catItem.selected && catItem.focused) ? "▸ " : "  "
                    textFormat: Text.PlainText
                    color: Theme.selectedFg
                    bold: true
                }
                Text {
                    text: catItem.title
                    textFormat: Text.PlainText
                    color: (catItem.selected && catItem.focused) ? Theme.selectedFg : (catItem.selected ? Theme.title : Theme.textSecondary)
                    bold: catItem.selected
                }
            }

            Row {
                width: parent.width
                height: 1
                spacing: 0

                Text {
                    text: catItem.selected ? "▌" : " "
                    textFormat: Text.PlainText
                    color: (catItem.selected && catItem.focused) ? Theme.selectedFg : (catItem.selected ? Theme.accentCyan : Theme.divLine)
                }
                Text {
                    text: "  " + catItem.valueText
                    textFormat: Text.PlainText
                    color: (catItem.selected && catItem.focused) ? Theme.selectedFg : Theme.textDim
                    clip: true
                }
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: catItem.activated()
        }
    }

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

    anchors.centerIn: parent
    width: Math.min(parent ? parent.width - 4 : 74, 74)
    height: Math.min(parent ? parent.height - 4 : 16, 16)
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
        } else if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) {
            root.focusPane = root.focusPane === 0 ? 1 : 0;
            event.accepted = true;
        } else if (event.key === Qt.Key_Right || event.key === Qt.Key_L) {
            if (root.focusPane === 0) {
                root.focusPane = 1;
            } else {
                root.nextOption();
            }
            event.accepted = true;
        } else if (event.key === Qt.Key_Left || event.key === Qt.Key_H) {
            if (root.focusPane === 1) {
                root.focusPane = 0;
            }
            event.accepted = true;
        } else if (event.key === Qt.Key_Up || event.key === Qt.Key_K) {
            if (root.focusPane === 0) {
                root.activeSection = (root.activeSection + 2) % 3;
            } else {
                root.prevOption();
            }
            event.accepted = true;
        } else if (event.key === Qt.Key_Down || event.key === Qt.Key_J) {
            if (root.focusPane === 0) {
                root.activeSection = (root.activeSection + 1) % 3;
            } else {
                root.nextOption();
            }
            event.accepted = true;
        } else if (event.key === Qt.Key_Space) {
            root.nextOption();
            event.accepted = true;
        } else if (event.key === Qt.Key_R) {
            root.resetDefaults();
            event.accepted = true;
        } else {
            // Modal key trap: consume all unhandled keys so nothing leaks to background panes
            event.accepted = true;
        }
    }

    Rectangle {
        id: dialogFrame
        anchors.fill: parent
        color: Theme.bg
        border.style: Border.Rounded
        border.color: Theme.borderFocus

        Item {
            id: innerArea
            anchors.fill: parent

            // Interior title bar
            Item {
                id: titleBar
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                }
                height: 1

                Text {
                    anchors {
                        left: parent.left
                        leftMargin: 2
                        verticalCenter: parent.verticalCenter
                    }
                    text: qsTr("Settings")
                    textFormat: Text.PlainText
                    color: Theme.title
                    bold: true
                }

                Item {
                    id: closeButton
                    anchors {
                        right: parent.right
                        rightMargin: 2
                        top: parent.top
                        bottom: parent.bottom
                    }
                    width: closeRow.implicitWidth

                    Row {
                        id: closeRow
                        spacing: 1

                        Text {
                            text: qsTr("[Esc]")
                            textFormat: Text.PlainText
                            color: Theme.accentAmber
                            bold: true
                        }
                        Text {
                            text: qsTr("Close")
                            textFormat: Text.PlainText
                            color: Theme.textDim
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.close()
                    }
                }
            }

            // Header hairline divider with T-junction into vertical rail seam
            Text {
                id: topDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    top: titleBar.bottom
                }
                height: 1
                text: "─".repeat(leftRail.width) + "┬" + "─".repeat(Math.max(1, width - leftRail.width - 1))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            // Interior footer bar
            Item {
                id: footerBar
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }
                height: 1

                Item {
                    id: resetButton
                    anchors {
                        left: parent.left
                        leftMargin: 2
                        top: parent.top
                        bottom: parent.bottom
                    }
                    width: resetRow.implicitWidth

                    Row {
                        id: resetRow
                        spacing: 1

                        Text {
                            text: "[R]"
                            textFormat: Text.PlainText
                            color: Theme.accentAmber
                            bold: true
                        }
                        Text {
                            text: qsTr("Reset All")
                            textFormat: Text.PlainText
                            color: Theme.textDim
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.resetDefaults()
                    }
                }

                Text {
                    anchors {
                        right: parent.right
                        rightMargin: 2
                        verticalCenter: parent.verticalCenter
                    }
                    text: root.focusPane === 0 ? qsTr("↑↓ Category  → Options  Space Cycle  Enter Done") : qsTr("↑↓ Select  ← Categories  Enter Done")
                    textFormat: Text.PlainText
                    color: Theme.textDim
                    clip: true
                }
            }

            // Footer hairline divider with inverted T-junction
            Text {
                id: bottomDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: footerBar.top
                }
                height: 1
                text: "─".repeat(leftRail.width) + "┴" + "─".repeat(Math.max(1, width - leftRail.width - 1))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            // Two-column split body (9 rows tall)
            Item {
                id: bodyArea
                anchors {
                    left: parent.left
                    right: parent.right
                    top: topDivider.bottom
                    bottom: bottomDivider.top
                }

                // Left rail: fixed 19-column Categories list
                Item {
                    id: leftRail
                    anchors {
                        left: parent.left
                        top: parent.top
                        bottom: parent.bottom
                    }
                    width: 19

                    Column {
                        anchors {
                            left: parent.left
                            right: parent.right
                            top: parent.top
                        }
                        spacing: 0

                        CategoryItem {
                            title: qsTr("Theme")
                            valueText: root.activeThemeShortName
                            selected: root.activeSection === 0
                            focused: root.focusPane === 0
                            onActivated: {
                                root.activeSection = 0;
                                root.focusPane = 1;
                            }
                        }

                        Item {
                            width: parent.width
                            height: 1
                        }

                        CategoryItem {
                            title: qsTr("Coloring")
                            valueText: root.settings.colorModeName
                            selected: root.activeSection === 1
                            focused: root.focusPane === 0
                            onActivated: {
                                root.activeSection = 1;
                                root.focusPane = 1;
                            }
                        }

                        Item {
                            width: parent.width
                            height: 1
                        }

                        CategoryItem {
                            title: qsTr("Layout")
                            valueText: root.layoutPresetName
                            selected: root.activeSection === 2
                            focused: root.focusPane === 0
                            onActivated: {
                                root.activeSection = 2;
                                root.focusPane = 1;
                            }
                        }
                    }
                }

                // Vertical 1-cell divider connecting topDivider (┬) to bottomDivider (┴)
                Item {
                    id: railDivider
                    anchors {
                        left: leftRail.right
                        top: parent.top
                        bottom: parent.bottom
                    }
                    width: 1
                    clip: true

                    Column {
                        anchors.fill: parent
                        spacing: 0

                        Repeater {
                            model: 12
                            delegate: Text {
                                text: "│"
                                textFormat: Text.PlainText
                                color: Theme.divLine
                            }
                        }
                    }
                }

                // Right content pane: Heading + Subtitle + Options + Description
                ColumnLayout {
                    anchors {
                        left: railDivider.right
                        right: parent.right
                        top: parent.top
                        bottom: parent.bottom
                    }
                    leftPadding: 2
                    rightPadding: 2
                    spacing: 0

                    // Section heading
                    Text {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        text: root.activeSection === 0 ? qsTr("UI Theme") : (root.activeSection === 1 ? qsTr("Packet Coloring") : qsTr("Pane Layout"))
                        textFormat: Text.PlainText
                        color: Theme.title
                        bold: true
                    }

                    // Category subtitle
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

                    // Options list (5-row slot)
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
                                        onClicked: {
                                            root.activeSection = 0;
                                            root.focusPane = 1;
                                            root.settings.theme = themeRow.themeItem.themeId;
                                        }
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
                                    onChosen: {
                                        root.activeSection = 1;
                                        root.focusPane = 1;
                                        root.settings.colorMode = colorRow.modelData.id;
                                    }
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
                                    onChosen: {
                                        root.activeSection = 2;
                                        root.focusPane = 1;
                                        root.layoutPresetSelected(layoutRow.modelData.id);
                                    }
                                }
                            }
                        }
                    }

                    Item {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                    }

                    // Active option description
                    Text {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        text: root.activeDescription
                        textFormat: Text.PlainText
                        color: Theme.textSecondary
                        clip: true
                    }
                }
            }
        }
    }
}
