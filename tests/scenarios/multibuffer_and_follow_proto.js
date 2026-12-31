// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Multi-buffer Packet Bytes tabs (Brotli-decompressed HTTP body),
// auto-switching from Packet Details, reverse byte lookup in secondary tvb,
// Follow Stream multi-protocol switching (HTTP <-> TCP), inline search (/ + n/N),
// and Jump-to-Packet (J).
/** @param {Runner} app */
function main(app) {
    app.expectText("ptyshark");
    app.expectText("GET /test.txt");

    // Jump to Frame #6 (HTTP/1.1 200 OK with Brotli-decompressed secondary buffer)
    app.press(":");
    app.typeText("6");
    app.press("Enter");
    app.expectText("Frame #6");
    app.expectText("HTTP/1.1 200 OK");

    // Multi-buffer data source tabs appear in Packet Bytes
    app.expectText("Packet (386 B)");
    app.expectText("Uncompressed entity body (66 B)");
    app.captureText("multibuffer-120x32.txt");

    // Selecting a decompressed field in Packet Details auto-switches Packet Bytes tab
    app.press("Tab"); // Focus Packet Details
    app.press("Down"); // Ethernet II
    app.press("Down"); // IPv4
    app.press("Down"); // TCP
    app.press("Down"); // HTTP
    app.press("Down"); // Line-based text data: text/plain (secondary data source)
    app.expectText("Line-based text data");
    app.expectText("[0..65 (66 B)]");
    app.expectText("This is a test f");
    app.captureText("multibuffer-auto-switch.txt");

    // Reverse lookup inside secondary buffer + manual '[' / ']' tab switching
    app.press("Tab"); // Focus Packet Bytes
    app.press("Home");
    app.expectText("Byte #0");
    app.expectText("This is a test file");

    app.press("[");
    app.expectText("52 54 00 61");
    app.press("]");
    app.expectText("This is a test f");

    // Follow Stream auto-opens highest-level protocol (HTTP) with [P] protocol pill
    app.press("Right", ["Shift"]);
    app.waitForText("Follow HTTP Stream");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.expectText("[P] HTTP (1/2)");
    app.expectText("GET /test.txt");
    app.captureText("follow-http.txt");

    // Inline in-stream search ('/' -> Enter -> n/N -> Esc clears highlight)
    app.press("/");
    app.expectText("Search:");
    app.typeText("HTTP");
    app.expectText("1/");
    app.press("Enter");
    app.expectText("Match 1/");
    app.captureText("follow-search.txt");

    app.press("n");
    app.expectText("Match 2/");
    app.press("N");
    app.expectText("Match 1/");

    // First Esc clears search without closing Follow Stream
    app.press("Escape");
    app.expectText("Follow HTTP Stream");
    app.expectNoText("Match 1/");

    // Cycle protocol via P: HTTP -> TCP -> HTTP
    app.press("P");
    app.waitForText("Follow TCP Stream");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.expectText("[P] TCP (2/2)");
    app.captureText("follow-tcp.txt");

    app.press("P");
    app.waitForText("Follow HTTP Stream");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.expectText("[P] HTTP (1/2)");

    // Jump to underlying packet via J (line 0 is GET /test.txt from Frame #4)
    app.press("Home");
    app.press("J");
    app.expectNoText("Follow HTTP Stream");
    app.expectText("Frame #4");

    // Wide viewport (148x46) visual check of multi-buffer Packet Bytes
    app.press(":");
    app.typeText("6");
    app.press("Enter");
    app.expectText("Frame #6");
    app.resize(148, 46);
    app.expectText("Packet (386 B)");
    app.captureText("multibuffer-148x46.txt");

    // Verify Follow Stream active search match contrast in Wireshark Dark theme
    app.press("O");
    app.press("Right");
    app.press("Down"); // Wireshark Dark
    app.expectText("● Wireshark Dark");
    app.press("Escape");

    app.press("Right", ["Shift"]);
    app.waitForText("Follow HTTP Stream");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.press("/");
    app.typeText("HTTP");
    app.press("Enter");
    app.expectText("Match 1/");
    const matchPos = app.findText("GET /test.txt HTTP/1.1");
    if (matchPos.length === 0) {
        app.fail("Expected active search match line in Follow HTTP Stream");
    }
    app.expectStyle(matchPos[0].x, matchPos[0].y, {
        foreground: "#FFFFFFFF",
        background: "#1F4B82FF"
    });
    // Move cursor off the active match to verify dedicated searchCurrent contrast (10.15:1)
    app.press("Down");
    app.expectStyle(matchPos[0].x, matchPos[0].y, {
        foreground: "#0D1117FF",
        background: "#F0B429FF"
    });
    app.press("Escape");
    app.press("Escape");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
