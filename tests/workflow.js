// SPDX-License-Identifier: GPL-2.0-or-later
/** @param {Runner} app */
function main(app) {
    app.expectText("Wireshark TUI");
    app.expectText("Frame 1:");
    app.press("Down");
    app.expectText("Frame 2:");
    app.press("/");
    app.typeText("frame.number == 3");
    app.press("Enter");
    app.expectText("1 / 4 packets");
    app.expectText("Frame 3:");
    app.press("Tab");
    app.press("Right");
    app.captureText("protocol-expanded.txt");
    app.press("Left");
    app.press("Down");
    app.expectText("[0..13 (14 B)]");
    app.press("Down");
    app.expectText("[14..33 (20 B)]");
    app.press("Down");
    app.expectText("[34..41 (8 B)]");
    app.press("Right");
    app.press("Down");
    app.expectText("[34..35 (2 B)]");
    app.press("Down");
    app.expectText("[36..37 (2 B)]");
    app.captureText("field-highlight.txt");
    app.captureStyled("field-highlight-styled.txt");
    app.press("Tab"); // focus bytes pane
    app.press("Home"); // byte 0 (Ethernet Destination MAC LG bit)
    app.expectText("Byte #0");
    app.expectText("[0..2 (3 B)]");
    app.press("Down"); // byte 16 (IPv4 Total Length)
    app.expectText("Byte #16");
    app.expectText("[16..17 (2 B)]");
    app.press("Down"); // byte 32
    app.expectText("Byte #32");
    app.press("Right"); // byte 33
    app.press("Right"); // byte 34 (UDP Source Port)
    app.expectText("Byte #34");
    app.expectText("[34..35 (2 B)]");
    app.expectText("Source Port: 68");
    app.press("Right"); // byte 35
    app.press("Right"); // byte 36 (UDP Destination Port)
    app.expectText("Byte #36");
    app.expectText("[36..37 (2 B)]");
    app.expectText("Destination Port: 67");
    app.captureText("reverse-lookup.txt");
    app.captureStyled("reverse-lookup-styled.txt");
    // Mouse click tests using dynamic item coordinates
    const bytesRect = app.itemRect("bytes");
    // Click on Byte 0 in hex area (offset +8 cols)
    app.click(bytesRect.x + 8, bytesRect.y);
    app.expectText("Byte #0");
    app.expectText("[0..2 (3 B)]");
    // Click on Byte 16 in hex area (row 1, offset +8 cols)
    app.click(bytesRect.x + 8, bytesRect.y + 1);
    app.expectText("Byte #16");
    app.expectText("[16..17 (2 B)]");
    // Click on Byte 0 in ASCII area (offset +57 cols)
    app.click(bytesRect.x + 57, bytesRect.y);
    app.expectText("Byte #0");
    app.press("/");
    app.press("A", ["Control"]);
    app.typeText("ip == (");
    app.press("Enter");
    app.expectText("unexpected in this context");
    app.expectText("Frame #3");
    app.press("/");
    app.press("A", ["Control"]);
    app.typeText("frame.number == 0");
    app.press("Enter");
    app.expectText("0 / 4 packets");
    app.expectNoText("Frame #3");
    app.press("/");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.press("Enter");
    app.expectText("4 / 4 packets");
    app.expectText("Frame 1:");
    app.expectText("udp.stream eq 0");
    app.press("Right");
    app.expectText("2 / 4 packets");
    app.expectText("udp.stream eq 0");
    app.press("Left");
    app.expectText("4 / 4 packets");
    // Follow Stream dialog via Shift+Right
    app.press("Right", ["Shift"]);
    app.waitForText("Follow UDP Stream (udp.stream eq 0)");
    app.expectText("Both Hosts");
    app.expectText("ASCII");
    app.captureText("follow-stream-ascii.txt");
    app.captureStyled("follow-stream-styled.txt");
    // Toggle direction
    app.press("D");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.expectText("Client → Server");
    // Toggle format to Hex Dump
    app.press("H");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.expectText("Hex Dump");
    app.captureText("follow-stream-hexdump.txt");
    // Test stream copy (Y) and line copy (Shift+Y)
    app.press("Y");
    app.expectText("Copied to clipboard");
    app.press("Y", ["Shift"]);
    app.expectText("Copied to clipboard");
    // Test multi-line selection via Shift+Down
    app.press("Down", ["Shift"]);
    app.expectText("Copy Sel (2L)");
    app.press("Down", ["Shift"]);
    app.expectText("Copy Sel (3L)");
    // Copy multi-line selection
    app.press("Y");
    app.expectText("Copied to clipboard (3 lines)");
    // Clear selection with Esc
    app.press("Escape");
    app.expectText("Copy Stream");
    // Select all lines via Ctrl+A
    app.press("A", ["Control"]);
    app.expectText("Copy Sel (34L)");
    app.press("Escape");
    app.expectText("Copy Stream");
    // Toggle mouse reporting mode via M
    app.press("M");
    app.expectText("Mouse: Native");
    app.press("M");
    app.expectText("Mouse: App");
    // Modal key trap: background hotkeys (1, 2, S) must not leak
    app.press("1");
    app.press("2");
    app.press("S");
    app.expectText("Follow UDP Stream");
    // Press Enter to apply filter and close
    app.press("Enter");
    app.expectNoText("Follow UDP Stream");
    app.expectText("2 / 4 packets");
    // Clear filter
    app.press("C");
    app.expectText("4 / 4 packets");
    // Test contextual copy in Packet List (Y and Ctrl+C)
    app.press("Y");
    app.expectText("Copied to clipboard");
    app.press("C", ["Control"]);
    app.expectText("Copied to clipboard");
    // Switch to Packet Details (Pane 2) and copy
    app.press("Tab");
    app.press("Y");
    app.expectText("Copied to clipboard");
    // Switch to Packet Bytes (Pane 3) and copy
    app.press("Tab");
    app.press("Y");
    app.expectText("Copied to clipboard");
    // Return to Packet List
    app.press("Tab");
    // Autocomplete popup and live syntax validation tests
    app.press("/");
    app.typeText("udp.");
    app.expectText("Suggestions");
    app.expectText("udp.port");
    app.captureText("autocomplete-fields.txt");
    app.press("Down");
    app.press("Down");
    app.press("Tab");
    app.expectText("udp.port ");
    app.expectText("Equal (eq)");
    app.captureText("autocomplete-operators.txt");
    // Mouse click on the first suggestion (==)
    app.click(10, 7);
    app.expectText("udp.port == ");
    app.typeText("67");
    app.expectText("[✓ Valid]");
    app.press("Enter");
    app.expectText("4 / 4 packets");
    app.press("C");
    app.expectText("Settings");
    app.press("O");
    app.expectText("UI Theme:");
    app.expectText("Packet Coloring:");
    app.captureText("settings-popup.txt");
    app.press("Down");
    app.press("Right");
    app.expectText("Text");
    // Verify modal key trap: background hotkeys (1, 2, S) must not leak through
    app.press("1");
    app.press("2");
    app.press("S");
    app.expectText("UI Theme:");
    app.press("Escape");
    app.expectText("4 / 4 packets");
    app.resize(60, 18);
    app.expectText("Resize terminal");
    app.resize(80, 24);
    app.expectText("Wireshark TUI");
    app.captureText("80x24.txt");
    app.resize(140, 40);
    app.captureText("140x40.txt");
    // Wide layout (>= 148 cols): verify mouse clicks & wheel work in Packet Details and Packet Bytes
    app.resize(160, 36);
    const wideProtocol = app.itemRect("protocol");
    app.click(wideProtocol.x + 4, wideProtocol.y + 1);
    app.expectText("Destination: Broadcast");
    app.expectText("[0..13 (14 B)]");
    const wideBytes = app.itemRect("bytes");
    app.click(wideBytes.x + 8, wideBytes.y + 1);
    app.expectText("Byte #16");
    app.expectText("[16..17 (2 B)]");
    app.scroll(wideBytes.x + 10, wideBytes.y + 2, 0, -1);
    app.expectNoText("000000  ff ff");
    app.scroll(wideBytes.x + 10, wideBytes.y + 2, 0, 1);
    app.expectText("000000  ff ff");
    app.captureText("160x36.txt");

    // DockWorkspace: collapse & restore pane (2), verify cannot hide last pane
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

    // DockWorkspace: Settings layout preset (Tabbed -> tab switch with 3) & reset (Alt+0)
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

    // Paint hygiene check: zero dirty-during-paint violations
    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
