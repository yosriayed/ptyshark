// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Display filter autocomplete popup, keyboard completion, dynamic mouse
// click on suggestion item, and live syntax validation.
/** @param {Runner} app */
function main(app) {
    app.expectText("ptyshark");
    app.press("/");
    app.typeText("udp.");
    app.expectText("Suggestions");
    app.expectText("udp.port");
    app.captureText("autocomplete-fields.txt");

    app.press("Down");
    app.press("Down");
    app.press("Tab");
    app.expectText("udp.port ");
    app.expectText("Equal (eq)");
    app.captureText("autocomplete-operators.txt");

    // Click the first suggestion row dynamically using filterSuggestions bounds
    // (+1 top border of Panel -> first ListView row is at y + 1).
    const popupRect = app.itemRect("filterSuggestions");
    const backdropRect = app.itemRect("filterBackdrop");
    if (backdropRect.height <= popupRect.height) {
        app.fail("Expected filterBackdrop to cover workspace below filterSuggestions");
    }
    app.click(popupRect.x + 6, popupRect.y + 1);
    app.expectText("udp.port == ");
    app.typeText("67");
    app.expectText("[✓ Valid]");
    app.press("Enter");
    app.expectText("4 / 4 packets");
    app.press("C");
    app.expectText("No display filter applied.");

    // Re-opening '/' with an active filter places cursor at the end (appends instead of wiping).
    app.press("/");
    app.typeText("tcp");
    app.press("Enter");
    app.expectText("0 / 4 packets");
    app.press("/");
    app.typeText(" or udp");
    app.expectText("tcp or udp");
    app.press("Escape");
    app.press("Escape");
    app.press("C");
    app.expectText("No display filter applied.");

    // Parenthesized autocomplete shows comparison/logical operators after '(udp.port '.
    app.press("/");
    app.typeText("(tcp) && (udp.port ");
    app.expectText("Suggestions");
    app.expectText("Equal (eq)");
    app.press("Escape");
    app.press("Escape");
    app.expectText("No display filter applied.");

    // Clicking the dimmed backdrop outside the popup dismisses suggestions while keeping filter focus.
    app.press("/");
    app.typeText("udp.");
    app.expectText("Suggestions");
    const openRect = app.itemRect("filterSuggestions");
    app.click(openRect.x + 6, openRect.y + openRect.height + 1);
    app.expectNoText("Suggestions");
    app.expectText("Enter Apply Filter");
    app.press("Escape");
    app.expectText("No display filter applied.");

    // Immediate Tab completion without waiting for the 75 ms debounce timer
    app.press("/");
    app.typeText("udp.srcp");
    app.press("Tab");
    app.expectText("udp.srcport ");
    app.press("Escape");
    app.press("Escape");
    app.expectText("No display filter applied.");

    // Empty-input Down/Up navigates suggestions without hijacking into filter history;
    // clicking a workspace pane after suggestions dismiss cleanly closes FilterBar.
    app.press("/");
    app.expectText("Suggestions");
    app.press("Down");
    app.press("Up");
    app.expectText("Suggestions");
    app.expectNoText("udp.port == 67");
    const bytesRect = app.itemRect("bytes");
    app.click(bytesRect.x + 8, bytesRect.y + 1);
    app.expectNoText("Suggestions");
    app.expectText("Enter Apply Filter");
    app.click(bytesRect.x + 8, bytesRect.y + 1);
    app.expectText("No display filter applied.");
    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
