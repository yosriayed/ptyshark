// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

import QtQml
import QmlTui
import Ptyshark

Popup {
    id: root

    property string fieldLabel: ""
    property string fieldAbbrev: ""
    property string fieldFilterExpr: ""
    property string fieldValue: ""
    property bool hasActiveFilter: false
    property int selectedIndex: 0

    readonly property var menuItems: {
        const list = [];
        if (root.fieldFilterExpr.length > 0) {
            list.push({
                id: "apply_selected",
                section: qsTr("Apply as Filter"),
                key: "1",
                label: qsTr("Selected"),
                action: Ptyshark.FieldFilterAction.Selected
            });
            list.push({
                id: "apply_not",
                section: qsTr("Apply as Filter"),
                key: "2",
                label: qsTr("Not Selected"),
                action: Ptyshark.FieldFilterAction.NotSelected
            });
            if (root.hasActiveFilter) {
                list.push({
                    id: "apply_and",
                    section: qsTr("Apply as Filter"),
                    key: "3",
                    label: qsTr("… and Selected"),
                    action: Ptyshark.FieldFilterAction.AndSelected
                });
                list.push({
                    id: "apply_or",
                    section: qsTr("Apply as Filter"),
                    key: "4",
                    label: qsTr("… or Selected"),
                    action: Ptyshark.FieldFilterAction.OrSelected
                });
                list.push({
                    id: "apply_and_not",
                    section: qsTr("Apply as Filter"),
                    key: "5",
                    label: qsTr("… and not Selected"),
                    action: Ptyshark.FieldFilterAction.AndNotSelected
                });
                list.push({
                    id: "apply_or_not",
                    section: qsTr("Apply as Filter"),
                    key: "6",
                    label: qsTr("… or not Selected"),
                    action: Ptyshark.FieldFilterAction.OrNotSelected
                });
            }
            list.push({
                id: "prepare_selected",
                section: qsTr("Prepare a Filter"),
                key: "P",
                label: qsTr("Prepare Selected"),
                action: Ptyshark.FieldFilterAction.Selected
            });
            if (root.hasActiveFilter) {
                list.push({
                    id: "prepare_and",
                    section: qsTr("Prepare a Filter"),
                    key: "A",
                    label: qsTr("Prepare … and Selected"),
                    action: Ptyshark.FieldFilterAction.AndSelected
                });
                list.push({
                    id: "prepare_or",
                    section: qsTr("Prepare a Filter"),
                    key: "O",
                    label: qsTr("Prepare … or Selected"),
                    action: Ptyshark.FieldFilterAction.OrSelected
                });
            }
            list.push({
                id: "copy_filter",
                section: qsTr("Copy"),
                key: "F",
                label: qsTr("Copy Filter Expression"),
                action: -1
            });
        }
        if (root.fieldValue.length > 0) {
            list.push({
                id: "copy_value",
                section: qsTr("Copy"),
                key: "V",
                label: qsTr("Copy Field Value"),
                action: -1
            });
        }
        return list;
    }

    signal applyFilterRequested(string expr, int action)
    signal prepareFilterRequested(string expr, int action)
    signal copyTextRequested(string text)

    function openForField(label: string, abbrev: string, filterExpr: string, value: string, activeFilter: bool): void {
        root.fieldLabel = label;
        root.fieldAbbrev = abbrev;
        root.fieldFilterExpr = filterExpr;
        root.fieldValue = value;
        root.hasActiveFilter = activeFilter;
        root.selectedIndex = 0;
        if (root.menuItems.length === 0) {
            return;
        }
        root.open();
    }

    function executeItem(index: int): void {
        if (index < 0 || index >= root.menuItems.length) {
            return;
        }
        const item = root.menuItems[index];
        root.close();
        if (item.id.startsWith("apply_")) {
            root.applyFilterRequested(root.fieldFilterExpr, item.action);
        } else if (item.id.startsWith("prepare_")) {
            root.prepareFilterRequested(root.fieldFilterExpr, item.action);
        } else if (item.id === "copy_filter") {
            root.copyTextRequested(root.fieldFilterExpr);
        } else if (item.id === "copy_value") {
            root.copyTextRequested(root.fieldValue);
        }
    }

    function executeByKey(keyStr: string): bool {
        const upper = keyStr.toUpperCase();
        for (let i = 0; i < root.menuItems.length; ++i) {
            if (root.menuItems[i].key === upper) {
                root.executeItem(i);
                return true;
            }
        }
        return false;
    }

    anchors.centerIn: parent
    width: Math.min(parent ? Math.max(44, parent.width - 6) : 64, 68)
    height: Math.min(parent ? Math.max(10, parent.height - 4) : 18, root.menuItems.length + 6)
    modal: true
    dimBackground: true
    closePolicy: Popup.CloseOnOutsideClick
    focusPolicy: Qt.StrongFocus

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape) {
            root.close();
        } else if (event.key === Qt.Key_Up) {
            if (root.selectedIndex > 0) {
                root.selectedIndex--;
            }
        } else if (event.key === Qt.Key_Down) {
            if (root.selectedIndex < root.menuItems.length - 1) {
                root.selectedIndex++;
            }
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            root.executeItem(root.selectedIndex);
        } else if (event.text && event.text.length === 1) {
            root.executeByKey(event.text);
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
                    clip: true
                    text: qsTr("Field Actions")
                    textFormat: Text.PlainText
                    color: Theme.title
                    bold: true
                }

                Text {
                    text: qsTr("[Esc] Close")
                    textFormat: Text.PlainText
                    color: Theme.textDim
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

            // Expression preview
            Text {
                id: exprPreview
                anchors {
                    left: parent.left
                    right: parent.right
                    top: topDivider.bottom
                    leftMargin: 2
                    rightMargin: 2
                }
                height: 1
                clip: true
                text: root.fieldFilterExpr.length > 0 ? root.fieldFilterExpr : root.fieldLabel
                textFormat: Text.PlainText
                color: Theme.accentCyan
                bold: true
            }

            Text {
                id: previewDivider
                anchors {
                    left: parent.left
                    right: parent.right
                    top: exprPreview.bottom
                }
                height: 1
                text: "─".repeat(Math.max(1, width))
                textFormat: Text.PlainText
                color: Theme.divLine
                clip: true
            }

            ListView {
                id: actionListView
                objectName: "fieldActionList"
                anchors {
                    left: parent.left
                    right: parent.right
                    top: previewDivider.bottom
                    bottom: parent.bottom
                }
                clip: true
                focusPolicy: Qt.NoFocus
                model: root.menuItems
                currentIndex: root.selectedIndex

                delegate: Item {
                    id: actionDelegate
                    required property int index
                    required property var modelData
                    readonly property bool isCurrent: actionDelegate.index === root.selectedIndex

                    width: Math.max(1, actionListView.width)
                    height: 1

                    Rectangle {
                        anchors.fill: parent
                        color: actionDelegate.isCurrent ? Theme.selectedBg : "transparent"
                    }

                    RowLayout {
                        anchors {
                            fill: parent
                            leftMargin: 2
                            rightMargin: 2
                        }
                        spacing: 1

                        Text {
                            Layout.preferredWidth: 2
                            Layout.minimumWidth: 2
                            text: actionDelegate.isCurrent ? "▸ " : "  "
                            textFormat: Text.PlainText
                            color: Theme.selectedFg
                            bold: true
                        }

                        Text {
                            Layout.preferredWidth: 4
                            Layout.minimumWidth: 4
                            text: "[" + actionDelegate.modelData.key + "]"
                            textFormat: Text.PlainText
                            color: actionDelegate.isCurrent ? Theme.selectedFg : Theme.accentAmber
                            bold: true
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.preferredWidth: 0
                            clip: true
                            text: actionDelegate.modelData.label
                            textFormat: Text.PlainText
                            color: actionDelegate.isCurrent ? Theme.selectedFg : Theme.textPrimary
                            bold: actionDelegate.isCurrent
                        }

                        Text {
                            text: actionDelegate.modelData.section
                            textFormat: Text.PlainText
                            color: actionDelegate.isCurrent ? Theme.selectedFg : Theme.textDim
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.executeItem(actionDelegate.index)
                    }
                }
            }
        }
    }
}
