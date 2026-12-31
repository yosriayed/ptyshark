#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Smoke-test a relocatable ptyshark release bundle installed via install.sh."""
import argparse
import fcntl
import os
import pty
import re
import select
import struct
import subprocess
import sys
import tempfile
import termios
import time
from pathlib import Path

STRIPPED_ENV_KEYS = {
    "XDG_DATA_HOME",
    "QT_ROOT_DIR",
    "QT_PLUGIN_PATH",
    "QML2_IMPORT_PATH",
    "QML_IMPORT_PATH",
    "LD_LIBRARY_PATH",
    "DYLD_LIBRARY_PATH",
    "PTYSHARK_LOG",
    "WIRESHARK_DATA_DIR",
    "DISPLAY",
    "WAYLAND_DISPLAY",
    "QT_QPA_PLATFORM",
}

FORBIDDEN_LIBS = ("Qt6Gui", "Qt6Widgets", "Qt6Test", "QtGui", "QtWidgets", "QtTest", "QmlTuiRunner")
ANSI_CURSOR_RE = re.compile(rb"\x1b\[[0-9;]*[HfC]")
ANSI_OTHER_RE = re.compile(rb"\x1b(?:\][^\x07\x1b]*(?:\x07|\x1b\\)|\[[0-?]*[ -/]*[@-~])")


def visible_text(raw: bytes) -> bytes:
    # TerminalDefault skips default-background space cells via cursor moves,
    # so turn cursor jumps into spaces before stripping SGR/OSC sequences.
    return ANSI_OTHER_RE.sub(b"", ANSI_CURSOR_RE.sub(b" ", raw))


def clean_env(home: Path) -> dict[str, str]:
    env = {k: v for k, v in os.environ.items() if k not in STRIPPED_ENV_KEYS}
    env["HOME"] = str(home)
    env["TERM"] = "xterm-256color"
    return env


def verify_linkage(binary: Path, env: dict[str, str]) -> None:
    if sys.platform == "darwin":
        out = subprocess.check_output(["otool", "-L", str(binary)], env=env, text=True)
    else:
        out = subprocess.check_output(["ldd", str(binary)], env=env, text=True)
        if "not found" in out:
            raise AssertionError(f"Unresolved shared library in {binary}:\n{out}")
    for forbidden in FORBIDDEN_LIBS:
        if forbidden in out:
            raise AssertionError(f"Forbidden library {forbidden} linked by {binary}:\n{out}")


def verify_interactive_pty(binary: Path, capture: Path, home: Path, env: dict[str, str]) -> None:
    log = home / "tui.log"
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))
    proc = subprocess.Popen(
        [str(binary), "-l", str(log), "-r", str(capture)],
        stdin=slave,
        stdout=slave,
        stderr=slave,
        env=env,
        close_fds=True,
    )
    os.close(slave)

    output = bytearray()

    def drain(timeout: float = 0.05) -> int:
        got = 0
        while select.select([master], [], [], timeout)[0]:
            try:
                chunk = os.read(master, 4096)
                if not chunk:
                    break
                output.extend(chunk)
                got += len(chunk)
            except OSError:
                break
            timeout = 0.0
        return got

    started = False
    try:
        deadline = time.time() + 10.0
        while time.time() < deadline:
            drain(0.05)
            if b"\x1b[?1049h" in output and b"ptyshark" in visible_text(bytes(output)):
                started = True
                break
            if proc.poll() is not None:
                break
        if started and proc.poll() is None:
            os.write(master, b"q")
            exit_deadline = time.time() + 5.0
            while time.time() < exit_deadline and proc.poll() is None:
                drain(0.05)
            drain(0.05)
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=5)
    finally:
        os.close(master)

    log_text = log.read_text(errors="replace") if log.exists() else "no log"
    assert started and proc.returncode == 0 and len(output) > 0, (
        f"started={started} rc={proc.returncode} out={len(output)}\n{log_text}"
    )
    assert b"\x1b[?1049l" in output, f"Missing alt-screen exit sequence\n{log_text}"
    assert "=== ptyshark session started at " in log_text, log_text
    for message in ("Wireshark Terminal UI started", "Wireshark Terminal UI stopped"):
        assert message not in log_text, log_text
        assert message.encode("utf-8") not in output, output


def main() -> int:
    parser = argparse.ArgumentParser(description="Smoke-test a packaged ptyshark tarball")
    parser.add_argument("--tarball", required=True)
    parser.add_argument("--capture", required=True)
    parser.add_argument("--installer", default="./install.sh")
    parser.add_argument("--expected-version", default="")
    parser.add_argument("--expected-ws-version", default="")
    args = parser.parse_args()

    with tempfile.TemporaryDirectory(prefix="ptyshark-smoke-") as tmp:
        home = Path(tmp) / "home"
        home.mkdir()
        install_env = clean_env(home)
        subprocess.run(
            ["sh", args.installer, "--from-file", args.tarball],
            env=install_env,
            check=True,
        )

        ptyshark = home / ".local" / "bin" / "ptyshark"
        assert ptyshark.exists(), f"Missing installed binary: {ptyshark}"

        resolved_bin = ptyshark.resolve()
        bundle_root = resolved_bin.parent.parent
        verify_linkage(resolved_bin, install_env)

        dumpcap = bundle_root / "bin" / "dumpcap"
        if dumpcap.exists():
            verify_linkage(dumpcap, install_env)

        qml_plugins = [
            p for p in (bundle_root / "qml").rglob("*")
            if p.is_file() and (p.suffix == ".dylib" or p.suffix == ".so" or ".so." in p.name)
        ]
        assert qml_plugins, f"Expected staged QML plugins under {bundle_root / 'qml'}"
        for plugin in qml_plugins:
            verify_linkage(plugin, install_env)

        for license_rel in ("LICENSE", "LICENSES/GPL-3.0.txt", "LICENSES/THIRD_PARTY.txt"):
            assert (bundle_root / license_rel).is_file(), f"Missing license file in bundle: {license_rel}"

        ver = subprocess.run([str(ptyshark), "--version"], env=install_env, text=True, capture_output=True, timeout=30)
        assert ver.returncode == 0, (ver.returncode, ver.stdout, ver.stderr)
        first_line = ver.stdout.splitlines()[0] if ver.stdout.splitlines() else ""
        assert first_line.startswith("ptyshark ") and "Wireshark " in first_line, (first_line, ver.stdout)
        if args.expected_version:
            expected_app = re.sub(r"^[vV](?=[0-9])", "", args.expected_version)
            assert expected_app in first_line, (expected_app, first_line)
        if args.expected_ws_version:
            assert f"Wireshark {args.expected_ws_version}" in first_line, (args.expected_ws_version, first_line)
        assert "+Wireshark " in ver.stdout and "+libwireshark " in ver.stdout, ver.stdout

        # Production bundle must not expose test-harness flags
        bad = subprocess.run([str(ptyshark), "--inspect"], env=install_env, text=True, capture_output=True, timeout=30)
        assert bad.returncode != 0, "Production ptyshark unexpectedly accepted --inspect"

        verify_interactive_pty(ptyshark, Path(args.capture), home, install_env)
        print("Bundle smoke test passed:", args.tarball)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
