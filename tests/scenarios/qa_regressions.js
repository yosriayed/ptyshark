// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: QA regression coverage for FileDialog mouse clicks, non-destructive
// failed Ctrl+O open, InterfacePicker single-click row selection with persistent
// BPF focus, Follow Stream [J] on filtered-out packets, 80x24 header integrity,
// and < 80x24 modal guard overlay.
/** @param {Runner} app */
function main(app) {
    app.expectText("ptyshark");
    app.expectText("Frame 1:");

    // 1. Non-destructive failed Ctrl+O open preserves active capture session.
    app.press("O", ["Control"]);
    app.waitForText("Open Capture File");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.typeText("/nonexistent/ptyshark-missing-capture.pcapng");
    app.press("Enter");
    app.expectText("Open Capture File");
    app.press("Escape");
    app.expectNoText("Open Capture File");
    app.expectText("Total: 4 pkts");
    app.expectText("Frame 1:");

    // 2. FileDialogPopup Browse directory click and Recent click complete cleanly without crashing.
    app.press("O", ["Control"]);
    app.waitForText("Open Capture File");
    const fileListRect = app.itemRect("fileListView");
    // Row 0 is ".." (parent directory) — clicking must not crash mid-delegate teardown.
    app.click(fileListRect.x + 4, fileListRect.y);
    app.expectText("Open Capture File");
    // Switch to Recent tab (dhcp.pcap was loaded initially or may be absent in fresh config).
    app.press("Tab");
    app.expectText("Recent");
    if (app.findText("No recent capture files yet.").length === 0) {
        const recentRect = app.itemRect("recentListView");
        app.click(recentRect.x + 6, recentRect.y);
        app.expectNoText("Open Capture File");
        app.expectText("Total: 4 pkts");
    } else {
        app.press("Escape");
        app.expectNoText("Open Capture File");
    }

    // 3. InterfacePicker single-click selects row and keeps keyboard focus on BPF input.
    app.press("I");
    app.waitForText("Select Capture Interface");
    const pickerRect = app.itemRect("interfacePicker");
    // Click a row area inside the picker list (header is inside border + title + header row -> y + 4).
    app.click(pickerRect.x + 8, pickerRect.y + 4);
    app.expectText("Select Capture Interface");
    app.typeText("tcp port 80");
    app.expectText("tcp port 80");
    app.press("Escape");
    app.expectNoText("Select Capture Interface");

    // 4. Follow Stream [J] Pkt on a filtered-out packet keeps modal open with inline hint.
    // Frames 1 and 3 belong to udp.stream eq 0; filtering to frame.number == 3 hides frame 1.
    app.press("/");
    app.typeText("frame.number == 3");
    app.press("Enter");
    app.expectText("1 / 4 packets");
    app.press("Right", ["Shift"]);
    app.waitForText("Follow UDP Stream (udp.stream eq 0)");
    app.waitForCondition(text => !text.includes("Loading stream"));
    // Line 0 belongs to Frame #1, which is hidden by "frame.number == 3".
    app.press("Home");
    app.press("J");
    app.expectText("Follow UDP Stream");
    app.expectText("hidden by filter");

    // 5. 80x24 Follow Stream header keeps "[Esc] Close" unclipped and modal hides under < 80x24.
    app.resize(80, 24);
    app.expectText("[Esc] Close");
    app.resize(60, 18);
    app.expectText("Resize terminal to at least 80 x 24");
    app.expectNoText("Follow UDP Stream");
    app.resize(120, 32);
    app.expectText("Follow UDP Stream");
    app.press("Escape");
    app.expectNoText("Follow UDP Stream");

    app.press("C");
    app.expectText("4 / 4 packets");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
