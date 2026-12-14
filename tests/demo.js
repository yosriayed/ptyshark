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
    app.sleep(1000);

    // Step down through TCP handshake to the HTTP GET and 200 OK packets
    app.press("Down");
    app.sleep(250);
    app.press("Down");
    app.sleep(250);
    app.press("Down");
    app.expectText("Frame #4");
    app.sleep(700);
    app.press("Down");
    app.sleep(250);
    app.press("Down");
    app.expectText("Frame #6");
    app.sleep(800);

    // 2. Protocol tree expansion & live Packet Bytes highlighting
    app.marker("Protocol Tree & Hex Highlight");
    app.press("Tab");
    app.sleep(350);
    app.press("Down"); // Ethernet II
    app.sleep(450);
    app.press("Down"); // IPv4
    app.sleep(450);
    app.press("Down"); // TCP
    app.sleep(450);
    app.press("Down"); // HTTP
    app.sleep(450);
    app.press("Right"); // Expand HTTP
    app.sleep(600);
    app.press("Down");
    app.sleep(450);
    app.press("Down");
    app.sleep(650);

    // 3. QmlTui.Dock: pane zoom & keyboard split resize
    app.marker("Pane Zoom & Split Resize");
    app.press("Z");
    app.expectText("[ZOOM]");
    app.sleep(850);
    app.press("Escape");
    app.expectNoText("[ZOOM]");
    app.sleep(400);

    app.press("R", ["Alt"]);
    app.expectText("Resize Pane");
    app.sleep(350);
    app.press("Right");
    app.sleep(250);
    app.press("Right");
    app.sleep(250);
    app.press("Up");
    app.sleep(350);
    app.press("Enter");
    app.expectNoText("Resize Pane");
    app.sleep(450);
    app.press("0", ["Alt"]);
    app.sleep(450);

    // 4. Display filter with live autocomplete & validation
    app.marker("Display Filter Autocomplete");
    app.press("/");
    app.sleep(350);
    typeSlowly("http", 140);
    app.expectText("Suggestions");
    app.sleep(600);
    app.press("Enter");
    app.expectText("2 / 10 packets");
    app.sleep(1000);

    // 5. Follow TCP Stream modal (ASCII -> Hex Dump)
    app.marker("Follow TCP Stream");
    app.press("Right", ["Shift"]);
    app.waitForText("Follow TCP Stream");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.sleep(1300);
    app.press("H");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.expectText("Hex Dump");
    app.sleep(1000);
    app.press("Escape");
    app.expectNoText("Follow TCP Stream");
    app.sleep(350);

    // Clear filter back to all packets
    app.press("C");
    app.expectText("10 / 10 packets");
    app.sleep(500);

    // 6. Settings modal with live theme & pane layout preset preview
    app.marker("Live Theme & Layout Presets");
    app.press("O");
    app.expectText("UI Theme");
    app.sleep(550);
    app.press("Right"); // Enter Theme options
    app.press("Down"); // Wireshark Light
    app.sleep(800);
    app.press("Up"); // Back to Wireshark Dark
    app.sleep(450);
    app.press("Left"); // Back to Categories
    app.press("Down"); // Packet Coloring
    app.sleep(350);
    app.press("Down"); // Pane Layout
    app.sleep(350);
    app.press("Right"); // Enter Layout options
    app.press("Down"); // Stacked
    app.sleep(650);
    app.press("Down"); // Columns
    app.sleep(800);
    app.press("Down"); // Tabbed
    app.sleep(800);
    app.press("Down"); // Back to Auto
    app.sleep(500);
    app.press("Escape");
    app.sleep(900);

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }

    app.stopRecording();
}
