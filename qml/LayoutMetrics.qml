// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound
pragma Singleton

import QtQml
import WiresharkTerminal

QtObject {
    readonly property int minTerminalWidth: 80
    readonly property int minTerminalHeight: 24
    readonly property int wideLayoutWidth: 148

    readonly property int headerSizeWidth: 90
    readonly property int headerCompactWidth: 95
    readonly property int headerFullWidth: 115
    readonly property int headerTimingWidth: 120

    readonly property int bytesBadgeWidth: 72
    readonly property int suggestionsBadgeWidth: 55

    readonly property int bottomBarClearWidth: 85
    readonly property int bottomBarQuitWidth: 85
    readonly property int bottomBarSettingsWidth: 95
    readonly property int bottomBarZoomWidth: 108

    readonly property int followHeaderClientWidth: 55
    readonly property int followHeaderServerWidth: 70
    readonly property int followHeaderMouseWidth: 75
    readonly property int followHeaderTotalWidth: 85

    function buildPresetLayoutJson(preset: int, wide: bool, collapsedIds: var, activeId: string): string {
        const collapsedList = collapsedIds || [];
        const isCollapsed = id => collapsedList.indexOf(id) !== -1;
        const leaf = id => ({
                    type: "leaf",
                    panes: [id],
                    currentPaneId: id,
                    tabBarPolicy: "auto",
                    collapsed: isCollapsed(id)
                });

        let tree;
        if (preset === Wstui.LayoutPreset.Columns) {
            tree = {
                type: "split",
                orientation: "horizontal",
                ratio: 0.42,
                ratioUserSet: true,
                first: leaf("packets"),
                second: {
                    type: "split",
                    orientation: "horizontal",
                    ratio: 0.48,
                    ratioUserSet: true,
                    first: leaf("details"),
                    second: leaf("bytes")
                }
            };
        } else if (preset === Wstui.LayoutPreset.Stacked) {
            tree = {
                type: "split",
                orientation: "vertical",
                ratio: 0.46,
                ratioUserSet: true,
                first: leaf("packets"),
                second: {
                    type: "split",
                    orientation: "vertical",
                    ratio: 0.5,
                    ratioUserSet: false,
                    first: leaf("details"),
                    second: leaf("bytes")
                }
            };
        } else if (preset === Wstui.LayoutPreset.Tabbed) {
            tree = {
                type: "split",
                orientation: "vertical",
                ratio: 0.52,
                ratioUserSet: true,
                first: leaf("packets"),
                second: {
                    type: "leaf",
                    groupId: "inspectGroup",
                    panes: ["details", "bytes"],
                    currentPaneId: activeId === "bytes" ? "bytes" : "details",
                    tabBarPolicy: "always",
                    collapsed: false
                }
            };
        } else {
            tree = {
                type: "split",
                orientation: "vertical",
                ratio: 0.48,
                ratioUserSet: true,
                first: leaf("packets"),
                second: {
                    type: "split",
                    orientation: wide ? "horizontal" : "vertical",
                    ratio: 0.5,
                    ratioUserSet: false,
                    first: leaf("details"),
                    second: leaf("bytes")
                }
            };
        }

        return JSON.stringify({
            version: 1,
            activePaneId: (activeId && activeId.length > 0) ? activeId : "packets",
            zoomedPaneId: "",
            root: tree
        });
    }
}
