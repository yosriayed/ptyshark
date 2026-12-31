// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Viewport guard (tooSmallOverlay) blocks background hotkeys when
// terminal is smaller than 80x24, restores UI on resize, and honors Q to quit
// directly from the modal overlay.
/** @param {Runner} app */
function main(app) {
    app.expectText("ptyshark");
    app.expectText("Frame 1:");

    // Shrink below 80x24 -> tooSmallOverlay takes over and blocks background hotkeys.
    app.resize(60, 18);
    app.expectText("Resize terminal to at least 80 x 24. Q: quit");
    app.press("?");
    app.expectNoText("Keyboard Shortcuts & Help");
    app.press("O");
    app.expectNoText("Settings");
    app.press("/");
    app.expectNoText("Apply Filter");

    // Restore normal size -> cockpit returns and accepts input.
    app.resize(120, 32);
    app.expectNoText("Resize terminal to at least");
    app.expectText("Frame 1:");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }

    // Shrink again and verify Q quits directly from tooSmallOverlay.
    app.resize(60, 18);
    app.expectText("Resize terminal to at least 80 x 24. Q: quit");
    app.press("q");
}
