// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import WiresharkTerminal

Item {
    id: root

    required property string themeValue
    required property string coloringValue
    required property string layoutValue
    required property int activeSection
    required property int focusPane

    signal categoryActivated(int section)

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
            valueText: root.themeValue
            selected: root.activeSection === 0
            focused: root.focusPane === 0
            onActivated: root.categoryActivated(0)
        }

        Item {
            width: parent.width
            height: 1
        }

        CategoryItem {
            title: qsTr("Coloring")
            valueText: root.coloringValue
            selected: root.activeSection === 1
            focused: root.focusPane === 0
            onActivated: root.categoryActivated(1)
        }

        Item {
            width: parent.width
            height: 1
        }

        CategoryItem {
            title: qsTr("Layout")
            valueText: root.layoutValue
            selected: root.activeSection === 2
            focused: root.focusPane === 0
            onActivated: root.categoryActivated(2)
        }
    }
}
