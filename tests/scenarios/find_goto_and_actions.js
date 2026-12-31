// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Find Packet (Filter / String / Hex + n/N), Go to Frame (#),
// Field Actions (Apply/Prepare/Copy), Display Filter History, Help overlay (?),
// and Open / Save / Overwrite file dialogs.
/** @param {Runner} app */
function main(app) {
    app.expectText("ptyshark");
    app.expectText("Frame 1:");

    // 1. Find Packet bar (Ctrl+F): Display Filter, String (Scope + Case), Hex, and n/N stepping
    app.press("F", ["Control"]);
    app.expectText("Find Packet");
    app.expectText("[Filter]");
    app.captureText("find-bar-filter.txt");
    app.typeText("frame.number == 3");
    app.press("Enter");
    app.expectText("Frame #3");
    app.expectText("Match in Frame #3");

    // Switch to String mode, cycle scope to Packet List, toggle case sensitivity
    app.press("M", ["Alt"]);
    app.expectText("[String:Details]");
    app.press("S", ["Alt"]);
    app.expectText("[String:List]");
    app.press("C", ["Alt"]);
    app.expectText("[String:List Aa]");
    app.captureText("find-bar-string.txt");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.typeText("ACK");
    app.press("Enter");
    app.expectText("Frame #4");

    // Case-insensitive Details search + n/N stepping after closing Find Bar
    app.press("C", ["Alt"]);
    app.press("S", ["Alt"]); // Bytes
    app.press("S", ["Alt"]); // Details
    app.expectText("[String:Details]");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.typeText("3d1d");
    app.press("Enter");
    app.expectText("Frame #1");
    app.press("Escape");
    app.expectNoText("Find Packet");

    app.press("n");
    app.expectText("Frame #2");
    app.press("N");
    app.expectText("Frame #1");

    // Hex Bytes search (UDP src 68 = 0x0044, dst 67 = 0x0043 -> Frame #3)
    // PacketDetailsPane must not clobber the matched byte range [34..37 (4 B)].
    app.press("F", ["Control"]);
    app.press("M", ["Alt"]);
    app.expectText("[Hex]");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.typeText("00 44 00 43");
    app.press("Enter");
    app.expectText("Frame #3");
    app.expectText("Byte #34");
    app.expectText("[34..37 (4 B)]");
    app.press("Escape");
    app.expectNoText("Find Packet");

    // 2. Go to Frame # via Ctrl+G and ':', including hidden-by-filter feedback
    app.press("G", ["Control"]);
    app.expectText("Go to Frame");
    app.captureText("goto-bar.txt");
    app.typeText("2");
    app.press("Enter");
    app.expectNoText("Go to Frame");
    app.expectText("Frame #2");

    app.press(":");
    app.expectText("Go to Frame");
    app.typeText("4");
    app.press("Enter");
    app.expectText("Frame #4");

    app.press("/");
    app.typeText("frame.number == 1");
    app.press("Enter");
    app.expectText("1 / 4 packets");
    app.press(":");
    app.typeText("3");
    app.press("Enter");
    app.expectText("Frame #3 is hidden by current display filter");
    app.press("C");
    app.expectText("4 / 4 packets");

    // 3. Field Actions popup (A and leaf Enter in Packet Details)
    app.press("Tab"); // Focus Packet Details
    app.press("Down"); // Ethernet II
    app.press("Down"); // IPv4
    app.press("Down"); // UDP
    app.press("Right"); // Expand UDP
    app.press("Down"); // Source Port: 68
    app.expectText("Source Port: 68");

    app.press("A");
    app.expectText("Field Actions");
    app.expectText("udp.srcport == 68");
    app.expectText("Apply as Filter");
    app.expectText("Prepare a Filter");
    app.expectText("Copy Filter Expression");
    app.expectText("Copy Field Value");
    app.captureText("field-actions.txt");

    // Copy Filter Expression via [F]
    app.press("F");
    app.expectNoText("Field Actions");
    app.expectText("Copied to clipboard");

    // Leaf Enter opens Field Actions; [P] prepares the filter in Display Filter bar
    app.press("Enter");
    app.expectText("Field Actions");
    app.press("P");
    app.expectNoText("Field Actions");
    app.expectText("udp.srcport == 68");
    app.expectText("[✓ Valid]");
    app.press("Enter");
    app.expectText("2 / 4 packets");

    // With an active filter, Field Actions exposes And/Or composition items
    app.press("Tab"); // Focus Packet Details
    app.press("Down"); // Ethernet II
    app.press("Down"); // IPv4
    app.press("Down"); // UDP
    app.press("Right"); // Expand UDP
    app.press("Down"); // Source Port: 68
    app.press("Down"); // Destination Port: 67
    app.press("A");
    app.expectText("… and Selected");
    app.expectText("… or Selected");
    app.captureText("field-actions-active-filter.txt");
    app.press("3"); // Apply ... and Selected
    app.expectNoText("Field Actions");
    app.expectText("(udp.srcport == 68) && (udp.dstport == 67)");
    app.expectText("2 / 4 packets");
    app.press("C");
    app.expectText("4 / 4 packets");

    // Right-clicking a protocol row in Packet Details focuses, selects without
    // toggling expansion, and opens Field Actions directly.
    app.clickText("User Datagram Protocol", 0, "right");
    app.expectText("Field Actions");
    app.expectText("udp");
    app.expectNoText("Source Port: 68");
    app.captureText("field-actions-right-click.txt");
    app.press("Escape");
    app.expectNoText("Field Actions");

    // 4. Display Filter History recall (Up/Down and Ctrl+P/Ctrl+N)
    app.press("/");
    app.press("Up");
    app.expectText("(udp.srcport == 68) && (udp.dstport == 67)");
    app.press("Up");
    app.expectText("udp.srcport == 68");
    app.press("Up");
    app.expectText("frame.number == 1");
    app.press("Down");
    app.expectText("udp.srcport == 68");
    app.press("Escape");

    app.press("/");
    app.press("P", ["Control"]);
    app.expectText("(udp.srcport == 68) && (udp.dstport == 67)");
    app.press("N", ["Control"]);
    app.expectNoText("(udp.srcport == 68) && (udp.dstport == 67)");
    app.press("Escape");

    // 5. Help overlay (?)
    app.press("?");
    app.expectText("Keyboard Shortcuts & Help");
    app.expectText("Display Filter, Find & Go To");
    app.captureText("help-overlay.txt");
    app.press("End");
    app.expectText("Capture & Files");
    app.captureText("help-overlay-scrolled.txt");
    app.press("?");
    app.expectNoText("Keyboard Shortcuts & Help");

    // 6. Open File dialog (Browse + Recent tabs) and Save/Export + Overwrite confirmation
    app.press("O", ["Control"]);
    app.expectText("Open Capture File");
    app.expectText("Browse");
    app.expectText("Recent (1)");
    app.captureText("open-file-browse.txt");
    app.press("Tab");
    app.expectText("dhcp.pcap");
    app.captureText("open-file-recent.txt");
    app.press("Escape");
    app.expectNoText("Open Capture File");

    // Filter to 2 packets and export Displayed Only to isolated artifact dir
    app.press("/");
    app.typeText("udp.srcport == 68");
    app.press("Enter");
    app.expectText("2 / 4 packets");

    app.press("S", ["Control"]);
    app.expectText("Save / Export Capture");
    app.expectText("All Packets (4)");
    app.expectText("Displayed Only (2)");
    app.captureText("save-dialog.txt");
    app.press("Tab");
    app.expectText("● Displayed Only (2)");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.typeText("artifacts/find_goto_and_actions/exported.pcapng");
    app.press("Enter");
    app.expectNoText("Save / Export Capture");
    app.expectText("Exported 2 displayed packets to exported.pcapng");

    // Save again to same path with default All Packets scope -> overwrite prompt ([Y]/[N])
    app.press("W");
    app.expectText("Save / Export Capture");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.typeText("artifacts/find_goto_and_actions/exported.pcapng");
    app.press("Enter");
    app.expectText("File exists — overwrite?");
    app.captureText("save-overwrite.txt");
    app.press("N"); // Cancel overwrite, keep the 2-packet displayed-only export
    app.expectNoText("File exists — overwrite?");
    app.press("Escape");
    app.expectNoText("Save / Export Capture");

    // Missing file path stays inline inside Open Capture File without closing the modal
    app.press("O", ["Control"]);
    app.expectText("Open Capture File");
    app.typeText("nonexistent-ptyshark-file.pcapng");
    app.press("Enter");
    app.expectText("Open Capture File");
    app.expectText("File not found");
    app.press("Escape");
    app.expectNoText("Open Capture File");

    // Reopen exported file via Ctrl+O -> verify 2-packet Displayed-Only export loaded
    app.press("O", ["Control"]);
    app.expectText("Open Capture File");
    app.typeText("artifacts/find_goto_and_actions/exported.pcapng");
    app.press("Enter");
    app.expectNoText("Open Capture File");
    app.expectText("exported.pcapng");
    app.expectText("Total: 2 pkts");

    // Reopen original dhcp.pcap from Recent Files tab, then verify [Y] overwrite
    app.press("O", ["Control"]);
    app.press("Tab");
    app.expectText("dhcp.pcap");
    app.press("Down"); // exported.pcapng is MRU #0, dhcp.pcap is MRU #1
    app.press("Enter");
    app.expectText("dhcp.pcap");
    app.expectText("Total: 4 pkts");

    app.press("W");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.typeText("artifacts/find_goto_and_actions/exported.pcapng");
    app.press("Enter");
    app.expectText("File exists — overwrite?");
    app.press("Y");
    app.expectNoText("Save / Export Capture");
    app.expectText("Saved 4 packets to exported.pcapng");

    // 7. Narrow viewport (80x24) layout audit, outside-click dismissal, and <80x24 modal guard
    app.resize(60, 18);
    app.expectText("Resize terminal");
    app.press("?");
    app.expectNoText("Keyboard Shortcuts & Help");
    app.press("O");
    app.expectNoText("UI Theme");

    app.resize(80, 24);
    app.press("F", ["Control"]);
    app.expectText("Find Packet");
    app.captureText("80x24-find.txt");
    app.press("Escape");

    app.press("?");
    app.expectText("Keyboard Shortcuts & Help");
    app.captureText("80x24-help.txt");
    app.press("Escape");

    app.press("S", ["Control"]);
    app.expectText("Save / Export Capture");
    app.captureText("80x24-save.txt");
    app.click(0, 0); // Outside-click rejects FileDialogPopup cleanly
    app.expectNoText("Save / Export Capture");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
