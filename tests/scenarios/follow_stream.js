// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Quick stream filter (Right/Left) and Follow Stream modal Popup
// (ASCII/HexDump, direction cycling, copy stream/line/selection, mouse mode, modal key trap).
/** @param {Runner} app */
function main(app) {
    app.expectText("Wireshark TUI");
    app.expectText("udp.stream eq 0");

    // Quick stream filter toggle
    app.press("Right");
    app.expectText("2 / 4 packets");
    app.expectText("udp.stream eq 0");
    app.press("Left");
    app.expectText("4 / 4 packets");

    // Follow Stream modal via Shift+Right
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

    // Stream copy (Y) and line copy (Shift+Y) — CopyToast must appear above modal Popup
    app.press("Y");
    app.expectText("Copied to clipboard");
    app.press("Y", ["Shift"]);
    app.expectText("Copied to clipboard");

    // Multi-line selection via Shift+Down
    app.press("Down", ["Shift"]);
    app.expectText("Copy Sel (2L)");
    app.press("Down", ["Shift"]);
    app.expectText("Copy Sel (3L)");
    app.press("Y");
    app.expectText("Copied to clipboard (3 lines)");

    // Clear selection with Esc, then Select All with Ctrl+A
    app.press("Escape");
    app.expectText("Copy Stream");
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

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
