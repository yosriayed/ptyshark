// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Packet list navigation, display filters, protocol tree highlight,
// hex/ASCII reverse byte lookup (keyboard & mouse), and contextual clipboard copy.
/** @param {Runner} app */
function main(app) {
    app.expectText("Wireshark TUI");
    app.expectText("Frame 1:");
    app.press("Down");
    app.expectText("Frame 2:");
    app.press("/");
    app.typeText("frame.number == 3");
    app.press("Enter");
    app.expectText("1 / 4 packets");
    app.expectText("Frame 3:");

    // Protocol tree expansion & byte-range highlights
    app.press("Tab");
    app.press("Right");
    app.captureText("protocol-expanded.txt");
    app.press("Left");
    app.press("Down");
    app.expectText("[0..13 (14 B)]");
    app.press("Down");
    app.expectText("[14..33 (20 B)]");
    app.press("Down");
    app.expectText("[34..41 (8 B)]");
    app.press("Right");
    app.press("Down");
    app.expectText("[34..35 (2 B)]");
    app.press("Down");
    app.expectText("[36..37 (2 B)]");
    app.captureText("field-highlight.txt");
    app.captureStyled("field-highlight-styled.txt");

    // Reverse lookup via keyboard in Packet Bytes pane
    app.press("Tab");
    app.press("Home");
    app.expectText("Byte #0");
    app.expectText("[0..2 (3 B)]");
    app.press("Down");
    app.expectText("Byte #16");
    app.expectText("[16..17 (2 B)]");
    app.press("Down");
    app.expectText("Byte #32");
    app.press("Right");
    app.press("Right");
    app.expectText("Byte #34");
    app.expectText("[34..35 (2 B)]");
    app.expectText("Source Port: 68");
    app.press("Right");
    app.press("Right");
    app.expectText("Byte #36");
    app.expectText("[36..37 (2 B)]");
    app.expectText("Destination Port: 67");
    app.captureText("reverse-lookup.txt");
    app.captureStyled("reverse-lookup-styled.txt");

    // Reverse lookup via mouse clicks in hex & ASCII columns
    const bytesRect = app.itemRect("bytes");
    app.click(bytesRect.x + 8, bytesRect.y);
    app.expectText("Byte #0");
    app.expectText("[0..2 (3 B)]");
    app.click(bytesRect.x + 8, bytesRect.y + 1);
    app.expectText("Byte #16");
    app.expectText("[16..17 (2 B)]");
    app.click(bytesRect.x + 57, bytesRect.y);
    app.expectText("Byte #0");

    // Invalid & empty display filters
    app.press("/");
    app.press("A", ["Control"]);
    app.typeText("ip == (");
    app.press("Enter");
    app.expectText("unexpected in this context");
    app.expectText("Frame #3");
    app.press("/");
    app.press("A", ["Control"]);
    app.typeText("frame.number == 0");
    app.press("Enter");
    app.expectText("0 / 4 packets");
    app.expectNoText("Frame #3");
    app.press("/");
    app.press("A", ["Control"]);
    app.press("Backspace");
    app.press("Enter");
    app.expectText("4 / 4 packets");
    app.expectText("Frame 1:");

    // Contextual copy in Packet List, Packet Details, and Packet Bytes
    app.press("Y");
    app.expectText("Copied to clipboard");
    app.press("C", ["Control"]);
    app.expectText("Copied to clipboard");
    app.press("Tab");
    app.press("Y");
    app.expectText("Copied to clipboard");
    app.press("Tab");
    app.press("Y");
    app.expectText("Copied to clipboard");

    // Wide layout (>= 148 cols): verify mouse clicks & wheel scrolling
    app.resize(160, 36);
    const wideProtocol = app.itemRect("protocol");
    app.click(wideProtocol.x + 4, wideProtocol.y + 1);
    app.expectText("Destination: Broadcast");
    app.expectText("[0..13 (14 B)]");
    const wideBytes = app.itemRect("bytes");
    app.click(wideBytes.x + 8, wideBytes.y + 1);
    app.expectText("Byte #16");
    app.expectText("[16..17 (2 B)]");
    app.scroll(wideBytes.x + 10, wideBytes.y + 2, 0, -1);
    app.expectNoText("000000  ff ff");
    app.scroll(wideBytes.x + 10, wideBytes.y + 2, 0, 1);
    app.expectText("000000  ff ff");
    app.captureText("160x36.txt");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
