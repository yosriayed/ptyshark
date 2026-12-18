// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Settings modal (theme pills, packet coloring, layout presets, modal key trap),
// responsive viewport breakpoints, and QmlTui.Dock workspace operations.
/** @param {Runner} app */
function main(app) {
    app.expectText("ptyshark");

    // Settings popup: two-column Categories/Options navigation, Terminal-theme opaque occlusion,
    // Reset All, and modal key trap.
    app.press("O");
    app.expectText("Settings");
    app.expectText("UI Theme");
    app.expectText("● Terminal Default");
    app.expectNoText("DHCP Request");
    const termStyled = app.styledText();
    if (termStyled.includes("#0000FFFF") || termStyled.includes("#00FFFFFF")) {
        app.fail("TerminalDefault theme leaked literal CSS RGB instead of ansi:* palette colors");
    }
    app.captureText("settings-terminal.txt");
    app.press("Right"); // enter Theme options
    app.press("Down");  // Wireshark Dark
    app.expectText("● Wireshark Dark");
    app.captureText("settings-theme.txt");
    app.press("Down");  // Wireshark Light
    app.expectText("● Wireshark Light");
    app.press("Down");  // back to Terminal Default
    app.expectText("● Terminal Default");
    app.press("Down");  // Wireshark Dark (verify Reset All below restores Terminal Default)
    app.expectText("● Wireshark Dark");
    app.press("Left");  // back to Categories
    app.press("Down");  // Packet Coloring
    app.expectText("Packet Coloring");
    app.expectText("● Auto (Match Theme)");
    app.press("Right"); // enter Coloring options
    app.press("Down");  // Dark (Adapted)
    app.press("Down");  // Text (Syntax)
    app.expectText("● Text (Syntax)");
    app.captureText("settings-coloring.txt");
    app.press("1");
    app.press("2");
    app.press("S");
    app.expectText("Packet Coloring");
    app.press("R");     // Reset All -> Terminal Default + Auto
    app.expectText("● Auto (Match Theme)");
    app.expectText("Terminal");
    app.press("Escape");
    app.expectText("Frame 1:");

    // Viewport resize breakpoints
    app.resize(60, 18);
    app.expectText("Resize terminal");
    app.resize(80, 24);
    app.expectText("ptyshark");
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
    app.press("Down");  // Coloring
    app.press("Down");  // Layout
    app.expectText("Pane Layout");
    app.press("Right"); // enter Layout options
    app.press("Down");  // Auto (from Custom after swap)
    app.press("Down");  // Stacked
    app.press("Down");  // Columns
    app.press("Down");  // Tabbed
    app.expectText("● Tabbed");
    app.captureText("settings-layout.txt");
    app.press("Escape");
    app.captureText("dock-tabbed.txt");
    app.press("2");
    app.expectText("Frame 1:");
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
    app.expectText("UI Theme");
    app.clickText("Coloring");
    app.expectText("Packet Coloring");
    app.clickText("Text (Syntax)");
    app.expectText("● Text (Syntax)");
    app.clickText("Reset All");
    app.expectText("● Auto (Match Theme)");
    app.press("Escape");
    app.expectText("Frame 1:");
    app.clickText("Shift+→ Follow");
    app.waitForText("Follow UDP Stream");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.clickText("Close");
    app.expectNoText("Follow UDP Stream");
    app.clickText("I Iface");
    app.expectText("Select Capture Interface");
    app.expectText("Start Capture");
    app.clickText("Close");
    app.expectNoText("Select Capture Interface");

    // Help popup displays both ptyshark and linked Wireshark versions
    app.press("?");
    app.expectText("Keyboard Shortcuts & Help");
    app.expectText("Wireshark ");
    app.captureText("help-popup.txt");
    app.press("Escape");
    app.expectNoText("Keyboard Shortcuts & Help");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
