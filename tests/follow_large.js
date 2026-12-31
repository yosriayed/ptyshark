// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Non-blocking Follow Stream loading, mid-load interaction & cancellation,
// bounded 5,000-line previews with pinned truncation banner, and format/direction/stream
// switching on a 100k-packet capture.
/** @param {Runner} app */
function main(app) {
    // Open, interact while worker is still loading, and cancel cleanly twice.
    for (let attempt = 0; attempt < 2; ++attempt) {
        app.press("Right", ["Shift"]);
        app.expectText("Loading stream");
        if (attempt === 1) {
            app.resize(140, 40);
            app.expectText("Loading stream");
            app.resize(120, 32);
        }
        app.press("M");
        app.expectText(attempt === 0 ? "Mouse: Native" : "Mouse: App");
        app.press("Escape");
        app.expectNoText("Follow UDP Stream");
    }

    app.press("Down");
    app.expectText("Frame 2:");
    app.press("Up");
    app.press("Right", ["Shift"]);
    app.waitForText("Line 1/5000", 10000);
    app.expectText("Follow UDP Stream (udp.stream eq 0)");
    app.expectText("Stream truncated at 5000 lines");
    app.press("End");
    app.expectText("Line 5000/5000");
    // Load +5,000 more lines via [L] More
    app.expectText("[L] More");
    app.press("L");
    app.waitForText("Line 5000/10000", 10000);
    app.press("Home");
    app.expectText("Line 1/10000");
    app.expectText("Stream truncated at 10000 lines");
    app.press("H");
    app.waitForText("Line 1/5000", 10000);
    app.expectText("Hex Dump");
    app.press("End");
    app.expectText("Stream truncated at 5000 lines");
    app.press("D");
    app.waitForText("Line 1/5000", 10000);
    app.expectText("Client → Server");
    app.expectText("Line 1/5000");
    app.press("D");
    app.waitForText("No payload data", 10000);
    app.expectNoText("Stream truncated");
    app.expectText("Server → Client");
    app.press("Right");
    app.waitForText("udp.stream eq 1", 10000);
    app.expectText("Stream: 1 of 2");
    app.press("Left");
    app.waitForText("udp.stream eq 0", 10000);
    app.expectText("Stream: 0 of 2");
    app.press("Escape");
    app.expectNoText("Follow UDP Stream");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
