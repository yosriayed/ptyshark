// SPDX-License-Identifier: GPL-2.0-or-later
// Deterministic README demo recording for wstui (used with CLOCK VIRTUAL).
/** @param {Runner} app */
function main(app) {
    function typeSlowly(text, delayMs) {
        for (let i = 0; i < text.length; ++i) {
            app.typeText(text[i]);
            app.sleep(delayMs);
        }
    }

    // 1. Wide 3-pane overview (Packet List + Packet Details + Packet Bytes)
    app.expectText("Wireshark TUI");
    app.expectText("GET /test.txt");
    app.marker("Overview");
    app.sleep(900);

    // Step down through TCP handshake to the HTTP GET and 200 OK packets
    app.press("Down");
    app.sleep(220);
    app.press("Down");
    app.sleep(220);
    app.press("Down");
    app.expectText("Frame #4");
    app.sleep(650);
    app.press("Down");
    app.sleep(220);
    app.press("Down");
    app.expectText("Frame #6");
    app.sleep(750);

    // 2. Protocol tree expansion & live Packet Bytes highlighting
    app.marker("Protocol Tree & Hex Highlight");
    app.press("Tab");
    app.sleep(300);
    app.press("Down"); // Ethernet II
    app.sleep(400);
    app.press("Down"); // IPv4
    app.sleep(400);
    app.press("Down"); // TCP
    app.sleep(400);
    app.press("Down"); // HTTP
    app.sleep(400);
    app.press("Right"); // Expand HTTP
    app.sleep(550);
    app.press("Down");
    app.sleep(400);
    app.press("Down");
    app.sleep(600);

    // 3. QmlTui.Dock: pane zoom & keyboard split resize
    app.marker("Pane Zoom & Split Resize");
    app.press("Z");
    app.expectText("[ZOOM]");
    app.sleep(800);
    app.press("Escape");
    app.expectNoText("[ZOOM]");
    app.sleep(350);

    app.press("R", ["Alt"]);
    app.expectText("Resize Pane");
    app.sleep(300);
    app.press("Right");
    app.sleep(220);
    app.press("Right");
    app.sleep(220);
    app.press("Up");
    app.sleep(300);
    app.press("Enter");
    app.expectNoText("Resize Pane");
    app.sleep(400);
    app.press("0", ["Alt"]);
    app.sleep(400);

    // 4. Display filter with live autocomplete & validation
    app.marker("Display Filter Autocomplete");
    app.press("/");
    app.sleep(300);
    typeSlowly("http", 130);
    app.expectText("Suggestions");
    app.sleep(550);
    app.press("Enter");
    app.expectText("2 / 10 packets");
    app.sleep(900);

    // 5. Follow Stream modal (auto-selects HTTP -> ASCII -> Hex Dump -> multi-line select & CopyToast)
    app.marker("Follow HTTP Stream");
    app.press("Right", ["Shift"]);
    app.waitForText("Follow HTTP Stream");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.sleep(1100);
    app.press("H");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.expectText("Hex Dump");
    app.sleep(850);
    app.press("Down", ["Shift"]);
    app.sleep(220);
    app.press("Down", ["Shift"]);
    app.expectText("Copy Sel (3L)");
    app.sleep(350);
    app.press("Y");
    app.expectText("Copied to clipboard (3 lines)");
    app.sleep(950);
    app.press("Escape"); // Clear selection
    app.sleep(250);
    app.press("Escape"); // Close Follow Stream
    app.expectNoText("Follow HTTP Stream");
    app.sleep(350);

    // Clear filter back to all packets
    app.press("C");
    app.expectText("10 / 10 packets");
    app.sleep(500);

    // 6. Settings modal with live theme, packet coloring, and pane layout preview
    app.marker("Settings: Theme, Coloring & Layout");
    app.press("O");
    app.expectText("UI Theme");
    app.sleep(500);
    app.press("Right"); // Enter Theme options
    app.press("Down"); // Wireshark Dark
    app.sleep(650);
    app.press("Down"); // Wireshark Light
    app.sleep(650);
    app.press("Down"); // Back to Terminal Default
    app.sleep(400);
    app.press("Left"); // Back to Categories
    app.press("Down"); // Packet Coloring
    app.expectText("Packet Coloring");
    app.sleep(350);
    app.press("Right"); // Enter Coloring options
    app.press("Down"); // Dark (Adapted)
    app.sleep(300);
    app.press("Down"); // Text (Syntax)
    app.expectText("● Text (Syntax)");
    app.sleep(650);
    app.press("Down"); // Classic (GUI)
    app.expectText("● Classic (GUI)");
    app.sleep(650);
    app.press("Down"); // Off (Plain)
    app.press("Down"); // Back to Auto (Match Theme)
    app.expectText("● Auto (Match Theme)");
    app.sleep(400);
    app.press("Left"); // Back to Categories
    app.press("Down"); // Pane Layout
    app.expectText("Pane Layout");
    app.sleep(350);
    app.press("Right"); // Enter Layout options
    app.press("Down"); // Stacked
    app.sleep(550);
    app.press("Down"); // Columns
    app.sleep(700);
    app.press("Down"); // Tabbed
    app.sleep(700);
    app.press("Down"); // Back to Auto
    app.sleep(400);
    app.press("Escape");
    app.sleep(450);

    // 7. Capture Interface Picker modal with BPF filter input
    app.marker("Capture Interface Picker");
    app.press("I");
    app.expectText("Select Capture Interface");
    app.sleep(550);
    app.press("Down");
    app.sleep(250);
    app.press("Down");
    app.sleep(300);
    typeSlowly("port 443", 90);
    app.sleep(750);
    app.press("Escape");
    app.expectNoText("Select Capture Interface");
    app.sleep(850);

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }

    app.stopRecording();
}
