// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
import QtQml
import QmlTui
import QmlTui.Controls
import WiresharkTerminal

Panel {
    id: root

    property string heading: ""
    property color headingColor: Theme.title

    property string badge: ""
    property color badgeColor: Theme.accentAmber

    property string trailingTitle: ""
    property color trailingTitleColor: Theme.textDim

    property string footerLeft: ""
    property color footerLeftColor: Theme.textDim

    property string footerRight: ""
    property color footerRightColor: Theme.textDim

    property bool active: false
    property alias borderColor: root.border.color

    border.style: Border.Rounded
    border.color: root.active ? Theme.borderFocus : Theme.border
    color: "transparent"

    title: Row {
        visible: root.heading !== "" || root.badge !== ""
        spacing: 1

        Text {
            visible: root.heading !== ""
            text: root.heading
            textFormat: Text.PlainText
            color: root.headingColor
        }

        Text {
            visible: root.badge !== ""
            text: root.badge
            textFormat: Text.PlainText
            color: root.badgeColor
        }
    }

    titleTrailing: Text {
        visible: root.trailingTitle !== ""
        text: root.trailingTitle
        textFormat: Text.PlainText
        color: root.trailingTitleColor
    }

    footer: Text {
        visible: root.footerLeft !== ""
        text: root.footerLeft
        textFormat: Text.PlainText
        color: root.footerLeftColor
    }

    footerTrailing: Text {
        visible: root.footerRight !== ""
        text: root.footerRight
        textFormat: Text.PlainText
        color: root.footerRightColor
    }
}
