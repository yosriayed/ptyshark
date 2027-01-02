// SPDX-License-Identifier: GPL-2.0-or-later
// Scenario: --run docked 4 Process pane (QmlTui.PtyView), SSLKEYLOGFILE/NODE_OPTIONS
// env injection, live PTY key passthrough ('q' does not quit), exit status, collapse/restore,
// Shift+Tab / Alt+Up / Ctrl+\ focus escape, and R re-run.
/** @param {Runner} app */
function main(app) {
    app.expectText("ptyshark");
    app.expectText("4 Process");

    // Child process started inside QmlTui.PtyView with TLS keylog env vars injected
    // (real-clock wall wait for OS child PTY process).
    app.waitForText("PTY_RUN_READY", 5000);
    app.waitForText("KEYLOG_OK=YES", 5000);
    app.waitForText("NODE_OK=YES", 5000);
    app.expectText("Running");
    app.expectText("TLS armed");
    app.expectNoText("e+0");
    app.captureText("run-running.txt");

    // Focus the running 4 Process pane via click on the PTY item (deterministic regardless
    // of stacked vs side-by-side layout) and verify single-letter shortcuts like 'q' pass
    // straight into the PTY rather than quitting ptyshark.
    const ptyRect = app.itemRect("processPty");
    app.click(ptyRect.x + 2, ptyRect.y + 1);
    app.expectText("Leave Terminal");
    app.typeText("qhello");
    app.press("Enter");

    // Child echoed our input and exited cleanly -> TUI stays open with Exit 0 + [R] Re-run.
    app.waitForText("GOT_LINE=qhello", 5000);
    app.waitForText("Exit 0", 5000);
    app.expectText("Re-run");
    app.captureText("run-exited.txt");

    // Collapse & restore the 4 Process pane with '4'
    app.press("4");
    app.expectText("+ 4 Process");
    app.press("4");
    app.expectNoText("+ 4 Process");
    app.expectText("GOT_LINE=qhello");

    // Re-run command with 'R' -> fresh PTY session starts, focus it, verify Tab stays in PTY
    // while Shift+Tab (Backtab), Alt+Up, and Ctrl+\ all escape cleanly back to the packet panes.
    app.press("R");
    app.waitForText("PTY_RUN_READY", 5000);
    app.waitForText("Running", 5000);
    const ptyRect2 = app.itemRect("processPty");
    app.click(ptyRect2.x + 2, ptyRect2.y + 1);
    app.expectText("Shift+Tab");
    app.expectText("Leave Terminal");
    app.press("Tab");
    app.expectText("Leave Terminal");
    app.press("Backtab");
    app.expectNoText("Leave Terminal");

    // Re-focus PTY, test Alt+Up escape
    app.click(ptyRect2.x + 2, ptyRect2.y + 1);
    app.expectText("Leave Terminal");
    app.press("Up", ["Alt"]);
    app.expectNoText("Leave Terminal");

    // Re-focus PTY, test legacy Ctrl+\ escape
    app.click(ptyRect2.x + 2, ptyRect2.y + 1);
    app.expectText("Leave Terminal");
    app.press("\\", ["Control"]);
    app.expectNoText("Leave Terminal");

    // Return to PTY, complete child cleanly so it exits 0 (leading whitespace proves Tab reached the PTY)
    app.click(ptyRect2.x + 2, ptyRect2.y + 1);
    app.expectText("Leave Terminal");
    app.typeText("done");
    app.press("Enter");
    app.waitForRegex("GOT_LINE=\\s+done", 5000);
    app.waitForText("Exit 0", 5000);

    const stats = app.frameStats();
    if (stats.dirtyDuringPaintTotal !== 0) {
        app.fail("Unexpected dirtyDuringPaintTotal: " + stats.dirtyDuringPaintTotal);
    }
}
