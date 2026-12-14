// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: Display filter autocomplete popup, keyboard completion, dynamic mouse
// click on suggestion item, and live syntax validation.
/** @param {Runner} app */
function main(app) {
    app.expectText("Wireshark TUI");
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
    // (+1 top border of Box -> first ListView row is at y + 1).
    const popupRect = app.itemRect("filterSuggestions");
    app.click(popupRect.x + 6, popupRect.y + 1);
    app.expectText("udp.port == ");
    app.typeText("67");
    app.expectText("[✓ Valid]");
    app.press("Enter");
    app.expectText("4 / 4 packets");
    app.press("C");
    app.expectText("No display filter applied.");

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
