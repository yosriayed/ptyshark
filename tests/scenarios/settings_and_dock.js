// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Settings modal (theme pills, packet coloring, layout presets, modal key trap),
// responsive viewport breakpoints, and QmlTui.Dock workspace operations.
/** @param {Runner} app */
function main(app) {
    app.expectText("Wireshark TUI");

    // Settings popup: verify theme pills, Terminal-theme opaque occlusion, coloring switch, and modal key trap
    app.press("O");
    app.expectText("UI Theme:");
    app.expectText("● WS Dark");
    app.expectText("Packet Coloring:");
    app.captureText("settings-popup.txt");
    app.press("Right"); // WS Light
    app.press("Right"); // Terminal Default
    app.expectText("● Terminal");
    app.expectNoText("DHCP Discover");
    app.expectNoText("255.255.255.255");
    app.press("Right"); // back to WS Dark
    app.expectText("● WS Dark");
    app.press("Down");
    app.press("Right");
    app.expectText("< Text >");
    app.press("1");
    app.press("2");
    app.press("S");
    app.expectText("UI Theme:");
    app.press("Escape");
    app.expectText("Frame 1:");

    // Viewport resize breakpoints
    app.resize(60, 18);
    app.expectText("Resize terminal");
    app.resize(80, 24);
    app.expectText("Wireshark TUI");
    app.captureText("80x24.txt");
    app.resize(140, 40);
    app.captureText("140x40.txt");
    app.resize(160, 36);

    // DockWorkspace: collapse & restore panes, verify cannot hide last pane
    app.press("2");
    app.expectText("+ 2 Packet Details");
    app.press("3");
    app.expectText("+ 3 Packet Bytes");
    app.press("1");
    app.expectText("1 Packet List");
    app.press("2");
    app.press("3");
    app.expectNoText("+ 2 Packet Details");
    app.expectNoText("+ 3 Packet Bytes");

    // DockWorkspace: zoom active pane (Z) and restore (Esc)
    app.press("Tab");
    app.press("Z");
    app.expectText("[ZOOM]");
    app.expectText("Unzoom");
    app.press("Escape");
    app.expectNoText("[ZOOM]");

    // DockWorkspace: keyboard resize mode (Alt+R -> Down -> Enter)
    const pktsBeforeResize = app.itemRect("packetsPane");
    app.press("R", ["Alt"]);
    app.expectText("Resize Pane");
    app.press("Down");
    app.press("Enter");
    app.expectNoText("Resize Pane");
    const pktsAfterResize = app.itemRect("packetsPane");
    if (pktsAfterResize.height <= pktsBeforeResize.height) {
        app.fail("Expected packetsPane height to grow in resize mode: before=" +
                 pktsBeforeResize.height + " after=" + pktsAfterResize.height);
    }

    // DockWorkspace: mouse sash drag on wide vertical divider (Details | Bytes)
    app.press("0", ["Alt"]);
    app.expectText("Layout reset to Auto");
    const bytesBeforeDrag = app.itemRect("bytesPane");
    const divX = bytesBeforeDrag.x - 1;
    const divY = Math.floor(bytesBeforeDrag.y + bytesBeforeDrag.height / 2);
    app.drag(divX, divY, divX - 8, divY);
    const bytesAfterDrag = app.itemRect("bytesPane");
    if (bytesAfterDrag.width <= bytesBeforeDrag.width) {
        app.fail("Expected mouse sash drag to widen bytesPane: before=" +
                 bytesBeforeDrag.width + " after=" + bytesAfterDrag.width);
    }

    // DockWorkspace: directional focus & swap (Alt+Down, Alt+Right, Alt+Shift+Left)
    app.press("0", ["Alt"]);
    app.press("Down", ["Alt"]);
    app.press("Right", ["Alt"]);
    app.press("Left", ["Alt", "Shift"]);
    if (app.itemRect("bytesPane").x >= app.itemRect("detailsPane").x) {
        app.fail("Expected Alt+Shift+Left to swap bytesPane left of detailsPane");
    }

    // DockWorkspace: Settings layout preset (Tabbed -> tab switch with 2/3) & reset (Alt+0)
    app.press("O");
    app.press("Down");
    app.press("Down");
    app.press("Right"); // Auto
    app.press("Right"); // Stacked
    app.press("Right"); // Columns
    app.press("Right"); // Tabbed
    app.expectText("< Tabbed >");
    app.press("Escape");
    app.captureText("dock-tabbed.txt");
    app.press("2");
    app.expectText("[Tree]");
    app.press("3");
    app.expectText("Offset  00 01");
    app.press("0", ["Alt"]);
    app.expectText("Layout reset to Auto");

    // BottomBar mouse clicks: actions that rebuild BottomBar's Repeater must not synchronously
    // delete the active ShortcutBadge delegate during its onClicked signal handler.
    app.clickText("/ Filter");
    app.expectText("Enter Apply Filter");
    app.clickText("Esc Cancel");
    app.expectText("/ Filter");
    app.clickText("Z Zoom");
    app.expectText("Z Unzoom");
    app.clickText("Z Unzoom");
    app.expectText("Z Zoom");
    app.clickText("O Settings");
    app.expectText("UI Theme:");
    app.press("Escape");
    app.expectText("Frame 1:");
    app.clickText("Shift+→ Follow");
    app.expectText("Follow UDP Stream");
    app.press("Escape");
    app.expectNoText("Follow UDP Stream");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
