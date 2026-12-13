// SPDX-License-Identifier: GPL-2.0-or-later
/** @param {Runner} app */
function main(app) {
    // These inputs must complete while the helper is still loading. A merely
    // deferred synchronous retap would block press() and fail this check.
    for (let attempt = 0; attempt < 2; ++attempt) {
        const opened = Date.now();
        app.press("Right", ["Shift"]);
        if (Date.now() - opened > 500) throw new Error("Opening blocked the TUI");
        app.expectText("Loading stream");
        if (attempt === 1) {
            app.waitForCondition((text, elapsed) => elapsed >= 200);
            app.resize(140, 40);
            app.expectText("Loading stream");
            app.resize(120, 32);
        }
        app.press("M");
        app.expectText(attempt === 0 ? "Mouse: Native" : "Mouse: App");
        const cancelled = Date.now();
        app.press("Escape");
        if (Date.now() - cancelled > 500) throw new Error("Cancellation blocked the TUI");
        app.expectNoText("Follow UDP Stream");
    }
    app.press("Down");
    app.expectText("Frame 2:");
    app.press("Up");
    app.press("Right", ["Shift"]);
    app.waitForText("Line 1/5001", 10000);
    app.expectText("Follow UDP Stream (udp.stream eq 0)");
    app.press("End");
    app.expectText("Stream truncated");
    app.expectText("Line 5001/5001");
    app.press("Home");
    app.expectText("Line 1/5001");
    app.expectNoText("Stream truncated");
    app.press("H");
    app.waitForText("Line 1/5001", 10000);
    app.expectText("Hex Dump");
    app.press("End");
    app.expectText("Stream truncated");
    app.press("D");
    app.waitForText("Line 1/5001", 10000);
    app.expectText("Client → Server");
    app.expectText("Line 1/5001");
    app.press("D");
    app.waitForText("No payload data", 10000);
    app.expectText("Server → Client");
    app.press("Right");
    app.waitForText("udp.stream eq 1", 10000);
    app.expectText("Stream: 1 of 2");
    app.press("Left");
    app.waitForText("udp.stream eq 0", 10000);
    app.expectText("Stream: 0 of 2");
    app.press("Escape");
    app.expectNoText("Follow UDP Stream");
}
