// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Interactive column sorting (header click + keyboard >/< / =),
// packet mark/ignore toggles (M / X / Ctrl+D), Help shortcut registry entries,
// and Follow Stream inline full-stream Export with overwrite confirmation.
/** @param {Runner} app */
function main(app) {
    app.expectText("ptyshark");
    app.expectText("Frame 1:");

    // 1. Column sorting via mouse click on Packet List header and keyboard > / < / =
    const packetsRect = app.itemRect("packets");
    app.click(packetsRect.x + 1, packetsRect.y); // Click "No." column header -> ascending
    app.expectText("Sorted by No. (ascending)");
    app.expectText("No. ▲");
    app.click(packetsRect.x + 1, packetsRect.y); // Click again -> descending
    app.expectText("Sorted by No. (descending)");
    app.expectText("No. ▼");
    app.captureText("sorted-desc.txt");

    // Flip back to ascending via '<', cycle column via '>', verify Protocol & Length arrows fit, and reset via '='
    app.press("<");
    app.expectText("Sorted by No. (ascending)");
    app.press(">");
    app.expectText("Sorted by Time (ascending)");
    const headerRow = app.region(packetsRect.x, packetsRect.y, packetsRect.width, 1).text();
    const protoOffset = headerRow.indexOf("Protocol");
    if (protoOffset < 0) {
        app.fail("Protocol header not visible: " + headerRow);
    }
    app.click(packetsRect.x + protoOffset + 1, packetsRect.y);
    app.expectText("Sorted by Protocol (ascending)");
    app.expectText("Protocol ▲");
    app.click(packetsRect.x + protoOffset + 1, packetsRect.y);
    app.expectText("Sorted by Protocol (descending)");
    app.expectText("Protocol ▼");
    const lengthOffset = headerRow.indexOf("Length");
    if (lengthOffset < 0) {
        app.fail("Length header not visible: " + headerRow);
    }
    app.click(packetsRect.x + lengthOffset + 1, packetsRect.y);
    app.expectText("Sorted by Length (ascending)");
    app.expectText("Length ▲");
    app.click(packetsRect.x + lengthOffset + 1, packetsRect.y);
    app.expectText("Sorted by Length (descending)");
    app.expectText("Length ▼");
    app.press("=");
    app.expectText("Restored default frame order");
    app.expectNoText("▲");
    app.expectNoText("▼");

    // 2. Packet Mark (M) and Ignore (X / Ctrl+D)
    app.press("M");
    app.expectText("Marked Frame #1");
    app.expectText("Marked: 1");
    app.captureStyled("marked-packet-styled.txt");
    app.press("D", ["Control"]);
    app.expectText("Ignored Frame #1");
    app.expectText("Ignored: 1");
    app.press("X");
    app.expectText("Unignored Frame #1");
    app.expectNoText("Ignored: 1");
    app.press("M");
    app.expectText("Unmarked Frame #1");
    app.expectNoText("Marked: 1");

    // 3. Help overlay includes new shortcut entries from ShortcutRegistry
    app.press("?");
    app.expectText("Packet List: Sort, Mark & Ignore");
    app.expectText("M / Ctrl+M");
    app.expectText("X / Ctrl+D");
    app.press("Escape");
    app.expectNoText("Keyboard Shortcuts & Help");

    // 4. Follow Stream inline Export ([E]) + overwrite prompt ([Y]/[N])
    app.press("Right", ["Shift"]);
    app.waitForText("Follow UDP Stream (udp.stream eq 0)");
    app.waitForCondition(text => !text.includes("Loading stream"));
    app.expectText("[E] Export");

    app.press("E");
    app.expectText("Export:");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.typeText("artifacts/sort_mark_and_stream_export/udp-stream-0.txt");
    app.press("Enter");
    app.waitForText("Exported", 5000);
    app.captureText("follow-exported.txt");

    // Re-export to same path triggers overwrite confirmation
    app.press("E");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.typeText("artifacts/sort_mark_and_stream_export/udp-stream-0.txt");
    app.press("Enter");
    app.waitForText("overwrite?", 5000);
    app.press("Y");
    app.waitForText("Exported", 5000);

    app.press("Escape");
    app.expectNoText("Follow UDP Stream");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
