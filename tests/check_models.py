#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare the experimental models with TShark from the same build."""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

frontend, tshark, captures = sys.argv[1:]
captures = Path(captures)
with tempfile.TemporaryDirectory(prefix="qmltui-model-tests-") as temporary:
    env = dict(os.environ, WIRESHARK_CONFIG_DIR=temporary)
    for key in ("DISPLAY", "WAYLAND_DISPLAY", "QT_QPA_PLATFORM"):
        env.pop(key, None)

    def inspect(path, *args):
        result = subprocess.run([frontend, "-r", str(path), "--inspect", *args],
                                env=env, text=True, encoding="utf-8", capture_output=True, timeout=60)
        assert result.returncode == 0, result.stderr
        return json.loads(result.stdout)

    for flag in ("-v", "--version"):
        ver = subprocess.run([frontend, flag], env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
        assert ver.returncode == 0, (flag, ver.returncode, ver.stderr)
        assert "Wireshark TUI" in ver.stdout, (flag, ver.stdout)

    help_res = subprocess.run([frontend, "--help"], env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
    assert help_res.returncode == 0, help_res.stderr
    for hidden in ("--inspect", "--follow-worker", "--benchmark", "--exercise"):
        assert hidden not in help_res.stdout, (hidden, help_res.stdout)

    positional = subprocess.run([frontend, str(captures / "dhcp.pcap"), "--inspect"],
                                env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
    assert positional.returncode == 0, positional.stderr
    assert json.loads(positional.stdout)["count"] == 4
    conflict = subprocess.run([frontend, "-r", str(captures / "dhcp.pcap"), str(captures / "dhcp.pcap"), "--inspect"],
                              env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
    assert conflict.returncode == 2

    # Verify -l / --log-file refuses symlinks (O_NOFOLLOW / Win32 reparse point) and does not follow them
    symlink_target = Path(temporary) / "symlink-target.log"
    symlink_log = Path(temporary) / "symlink.log"
    try:
        symlink_log.symlink_to(symlink_target)
    except OSError:
        # Unprivileged Windows accounts without Developer Mode cannot create symlinks.
        pass
    else:
        sym_res = subprocess.run([frontend, "--log-file", str(symlink_log), "--inspect"],
                                 env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
        assert sym_res.returncode == 2
        assert not symlink_target.exists()

    for filename in ("dhcp.pcap", "dhcp.pcapng", "http.pcap", "dns_port.pcap"):
        path = captures / filename
        data = inspect(path, "--exercise")
        reference = subprocess.run([tshark, "-n", "-r", str(path), "-T", "fields", "-e", "frame.number"],
                                   env=env, text=True, encoding="utf-8", capture_output=True, check=True).stdout.splitlines()
        assert data["count"] == len(reference), filename
        assert [row["frame"] for row in data["rows"]] == [int(n) for n in reference[:256]], filename
        selected = min(2, len(reference))
        expression = f"frame.number == {selected}"
        filtered = inspect(path, "-Y", expression)
        assert filtered["count"] == 1 and filtered["rows"][0]["frame"] == selected, filename
        raw = subprocess.run([tshark, "-n", "-r", str(path), "-Y", expression, "-T", "jsonraw"],
                             env=env, text=True, encoding="utf-8", capture_output=True, check=True)
        assert filtered["bytes"] == json.loads(raw.stdout)[0]["_source"]["layers"]["frame_raw"][0], filename
        assert any(f"Frame {selected}:" in node["label"] for node in filtered["tree"]), filename
        assert any("Internet Protocol" in node["label"] for node in filtered["tree"]), filename
        none = inspect(path, "-Y", "frame.number == 0")
        assert none["count"] == 0 and none["tree"] == [] and none["bytes"] == "", filename

    # Verify stream detection on HTTP (TCP stream 0) and DNS (UDP streams)
    http_data = inspect(captures / "http.pcap")
    assert http_data["selected_stream"] == "tcp.stream eq 0"
    assert http_data["selected_stream_id"] == 0
    assert http_data["selected_stream_proto"] == "TCP"

    dns_data_0 = inspect(captures / "dns_port.pcap", "--row", "0")
    assert dns_data_0["selected_stream"] == "udp.stream eq 0"
    assert dns_data_0["selected_stream_id"] == 0
    assert dns_data_0["selected_stream_proto"] == "UDP"

    dns_data_2 = inspect(captures / "dns_port.pcap", "--row", "2")
    assert dns_data_2["selected_stream"] == "udp.stream eq 1"
    assert dns_data_2["selected_stream_id"] == 1
    assert dns_data_2["selected_stream_proto"] == "UDP"

    # Retapping a large capture must not publish a status update for every
    # packet. Both display formats must stay bounded at the preview limit.
    large = Path(temporary) / "large-follow.pcap"
    subprocess.run([sys.executable, str(Path(__file__).with_name("make_capture.py")),
                    str(large), "--packets", "100000"], check=True)
    followed = inspect(large, "--inspect-follow")
    assert followed["follow_updates"] < 1000, followed["follow_updates"]
    for key in ("follow", "follow_hex"):
        stream = followed[key]
        assert stream["valid"] and stream["totalBytes"] == 800000, key
        assert len(stream["lines"]) == 5001, key
        assert "Stream truncated" in stream["lines"][-1]["text"], key
        assert all(len(line["text"]) <= 120 for line in stream["lines"]), key

    scenario_env = dict(env,
                        QMLTUI_RUNNER_SCRIPT=str(Path(__file__).with_name("follow_large.js")),
                        QMLTUI_RUNNER_ARTIFACT_DIR=str(Path(temporary) / "follow-artifacts"),
                        QMLTUI_RUNNER_COLUMNS="120", QMLTUI_RUNNER_ROWS="32",
                        QMLTUI_RUNNER_TIMEOUT_MS="15000",
                        WIRESHARK_TUI_LOG=str(Path(temporary) / "follow.log"))
    scenario = subprocess.run([frontend, "-r", str(large)], env=scenario_env,
                              text=True, encoding="utf-8", capture_output=True, timeout=30)
    scenario_result = json.loads((Path(temporary) / "follow-artifacts/result.json").read_text(encoding="utf-8"))
    assert scenario.returncode == 0 and scenario_result["status"] == "passed", scenario_result
    session_log = (Path(temporary) / "follow.log").read_text(encoding="utf-8")
    assert "Destroyed while process" not in session_log
    # Logging must survive QML destruction, then replay once to restored stderr.
    # A successful exit alone cannot detect the intermittent closed-FILE crash.
    for message in ("Wireshark Terminal UI started", "Wireshark Terminal UI stopped"):
        assert session_log.count(message) == 1, session_log
        assert scenario.stderr.count(message) == 1, scenario.stderr

    # Early returns use the same logging cleanup as normal UI shutdown.
    for name, args, diagnostic in (
        ("inspect", ["--inspect"], "Missing -r with --inspect"),
        ("row", ["--row", "invalid"], "Invalid --row"),
        ("worker", ["--follow-worker", "invalid"], "Invalid follow-worker specification"),
    ):
        error_log = Path(temporary) / f"{name}-error.log"
        result = subprocess.run([frontend, "--log-file", str(error_log), *args],
                                env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
        assert result.returncode == 2, (name, result.returncode, result.stderr)
        assert diagnostic in error_log.read_text(encoding="utf-8"), name

    # A persistent helper must answer multiple requests using the same capture
    # prefix. Simulate a live file that already contains newer packets.
    commands = [{"request": n + 1, "proto": "UDP", "stream": 0,
                 "direction": 0, "format": n} for n in range(2)]
    worker = subprocess.run(
        [frontend, "--follow-worker", json.dumps({"path": str(large), "frames": 20})],
        input="".join(json.dumps(command) + "\n" for command in commands),
        env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
    assert worker.returncode == 0, worker.stderr
    replies = [json.loads(line) for line in worker.stdout.splitlines()]
    assert [reply["request"] for reply in replies] == [1, 2]
    assert all(reply["data"]["valid"] and reply["data"]["totalBytes"] == 160 for reply in replies)
    assert replies[1]["data"]["lines"][0]["text"].startswith("00000000")

    # Advancing frames in follow-worker must reload capture records and discover newer streams/payloads
    live_commands = [
        {"request": 1, "proto": "UDP", "stream": 0, "direction": 0, "format": 0, "frames": 20},
        {"request": 2, "proto": "UDP", "stream": 0, "direction": 0, "format": 0, "frames": 50},
        {"request": 3, "proto": "UDP", "stream": 1, "direction": 0, "format": 0, "frames": 50},
    ]
    live_worker = subprocess.run(
        [frontend, "--follow-worker", json.dumps({"path": str(large), "frames": 20})],
        input="".join(json.dumps(cmd) + "\n" for cmd in live_commands),
        env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
    assert live_worker.returncode == 0, live_worker.stderr
    live_replies = [json.loads(line) for line in live_worker.stdout.splitlines()]
    assert live_replies[0]["data"]["valid"] and live_replies[0]["data"]["totalBytes"] == 160
    assert live_replies[1]["data"]["valid"] and live_replies[1]["data"]["totalBytes"] == 400
    assert live_replies[2]["data"]["valid"] and live_replies[2]["data"]["totalBytes"] == 400
    assert live_replies[2]["data"]["streamId"] == 1

    # Advancing frames on dns_port.pcap from 2 frames to 4 frames discovers UDP stream 1
    dns_worker = subprocess.run(
        [frontend, "--follow-worker", json.dumps({"path": str(captures / "dns_port.pcap"), "frames": 2})],
        input="".join([
            json.dumps({"request": 1, "proto": "UDP", "stream": 1, "direction": 0, "format": 0, "frames": 2}) + "\n",
            json.dumps({"request": 2, "proto": "UDP", "stream": 1, "direction": 0, "format": 0, "frames": 4}) + "\n",
        ]),
        env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
    assert dns_worker.returncode == 0, dns_worker.stderr
    dns_replies = [json.loads(line) for line in dns_worker.stdout.splitlines()]
    assert dns_replies[0]["data"]["valid"] and dns_replies[0]["data"]["streamId"] == 0
    assert dns_replies[0]["data"]["streamCount"] == 1
    assert dns_replies[1]["data"]["valid"] and dns_replies[1]["data"]["streamId"] == 1
    assert dns_replies[1]["data"]["streamCount"] == 2

    missing_worker = subprocess.run(
        [frontend, "--follow-worker", json.dumps({"path": str(large) + ".missing", "frames": 20})],
        input="", env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
    assert missing_worker.returncode != 0 and missing_worker.stderr.strip()

    tcp_reference = inspect(captures / "http.pcap", "--inspect-follow")
    tcp_worker = subprocess.run(
        [frontend, "--follow-worker", json.dumps({"path": str(captures / "http.pcap"),
                                                 "frames": tcp_reference["count"]})],
        input=json.dumps({"request": 1, "proto": "TCP", "stream": 0, "direction": 0, "format": 0}) + "\n",
        env=env, text=True, encoding="utf-8", capture_output=True, timeout=30)
    assert tcp_worker.returncode == 0, tcp_worker.stderr
    assert json.loads(tcp_worker.stdout)["data"] == tcp_reference["follow"]

    # Preserve ASCII sanitizing, CRLF handling and wrapping at 120 columns,
    # including a CR exactly at a wrap boundary and long newline-free data.
    payloads = [b"X" * 120 + b"\r\n", b"X" * 119 + b"\r\r\n",
                b"\nhello\t\x00\xff\r\nlast\r", b"Z" * 60000]
    wrapping = Path(temporary) / "follow-wrapping.pcap"
    with wrapping.open("wb") as output:
        output.write(struct.pack("<IHHIIII", 0xa1b2c3d4, 2, 4, 0, 0, 65535, 1))
        for n, payload in enumerate(payloads):
            ip = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 28 + len(payload), n, 0, 64, 17, 0,
                             bytes([192, 0, 2, 1]), bytes([192, 0, 2, 2]))
            packet = (bytes.fromhex("0200000000020200000000010800") + ip +
                      struct.pack("!HHHH", 40000, 40001, 8 + len(payload), 0) + payload)
            output.write(struct.pack("<IIII", 1700000000 + n, 0, len(packet), len(packet)))
            output.write(packet)
    expected = []
    for payload in payloads:
        sanitized = "".join(chr(c) if c in (9, 10, 13) or 32 <= c <= 126 else "." for c in payload)
        chunks = sanitized.split("\n")
        if sanitized.endswith("\n"):
            chunks.pop()
        for chunk in chunks:
            if chunk.endswith("\r"):
                chunk = chunk[:-1]
            expected.extend([chunk[i:i + 120] for i in range(0, len(chunk), 120)] or [""])
    wrapping_data = inspect(wrapping, "--inspect-follow")["follow"]
    assert [line["text"] for line in wrapping_data["lines"]] == expected

    # Verify color modes (Dark adapted, Text syntax, Classic desktop, Off)
    dark_http = inspect(captures / "http.pcap")
    assert dark_http["color_mode"] == "Dark"
    assert dark_http["rows"][0]["bg"] == "#2b3f20"
    assert dark_http["rows"][0]["fg"] == "#cff3a5"

    text_http = inspect(captures / "http.pcap", "--color-mode", "text")
    assert text_http["color_mode"] == "Text"
    assert text_http["rows"][0]["bg"] == ""
    assert text_http["rows"][0]["fg"] == "#cff3a5"

    classic_http = inspect(captures / "http.pcap", "--color-mode", "classic")
    assert classic_http["color_mode"] == "Classic"
    assert classic_http["rows"][0]["bg"] == "#e4ffc7"
    assert classic_http["rows"][0]["fg"] == "#12272e"

    off_http = inspect(captures / "http.pcap", "--color-mode", "off")
    assert off_http["color_mode"] == "Off"
    assert off_http["rows"][0]["bg"] == ""
    assert off_http["rows"][0]["fg"] == ""

    # Verify dark-mode preserves alert rules (Bad TCP dark slate background and red alert text)
    bad_tcp = inspect(captures / "tcp-badsegments.pcap")
    assert bad_tcp["rows"][5]["bg"] == "#12272e"
    assert bad_tcp["rows"][5]["fg"] == "#f78787"

    # Verify schema-v1 tui_settings.ini persistence across launches
    settings_file = Path(temporary) / "tui_settings.ini"
    settings_file.write_text(
        "[General]\nschema_version=1\ncolor_mode=text\ntheme=ws-light\nlayout_preset=tabbed\n",
        encoding="utf-8",
    )
    persisted_text = inspect(captures / "http.pcap")
    assert persisted_text["color_mode"] == "Text", persisted_text["color_mode"]
    assert persisted_text["theme"] == "ws-light", persisted_text["theme"]
    assert persisted_text["layout_preset"] == "tabbed", persisted_text["layout_preset"]
    assert persisted_text["rows"][0]["bg"] == ""
    assert persisted_text["rows"][0]["fg"] == "#cff3a5"

    settings_file.write_text(
        "[General]\nschema_version=1\ncolor_mode=classic\ntheme=terminal\nlayout_preset=columns\n",
        encoding="utf-8",
    )
    persisted_classic = inspect(captures / "http.pcap")
    assert persisted_classic["color_mode"] == "Classic", persisted_classic["color_mode"]
    assert persisted_classic["theme"] == "terminal", persisted_classic["theme"]
    assert persisted_classic["layout_preset"] == "columns", persisted_classic["layout_preset"]
    assert persisted_classic["rows"][0]["bg"] == "#e4ffc7"
    assert persisted_classic["rows"][0]["fg"] == "#12272e"

    # Unknown schema_version falls back cleanly to defaults
    settings_file.write_text(
        "[General]\nschema_version=99\ncolor_mode=off\ntheme=terminal\n",
        encoding="utf-8",
    )
    unknown_schema = inspect(captures / "http.pcap")
    assert unknown_schema["color_mode"] == "Dark", unknown_schema["color_mode"]
    assert unknown_schema["theme"] == "ws-dark", unknown_schema["theme"]
    assert unknown_schema["layout_preset"] == "auto", unknown_schema["layout_preset"]

    settings_file.unlink()
    default_revert = inspect(captures / "http.pcap")
    assert default_revert["color_mode"] == "Dark", default_revert["color_mode"]
    assert default_revert["theme"] == "ws-dark", default_revert["theme"]
    assert default_revert["layout_preset"] == "auto", default_revert["layout_preset"]

    empty = Path(temporary) / "empty.pcap"
    empty.write_bytes(struct.pack("<IHHIIII", 0xa1b2c3d4, 2, 4, 0, 0, 65535, 1))
    assert inspect(empty, "--exercise")["count"] == 0
    malformed = Path(temporary) / "malformed.pcap"
    malformed.write_bytes(b"not a capture")
    truncated = Path(temporary) / "truncated.pcap"
    truncated.write_bytes((captures / "dhcp.pcap").read_bytes()[:-10])
    for path, args in [(Path(temporary) / "missing.pcap", []), (malformed, []),
                       (truncated, []), (captures / "dhcp.pcap", ["-Y", "ip == ("])]:
        result = subprocess.run([frontend, "-r", str(path), "--inspect", *args],
                                env=env, text=True, encoding="utf-8", capture_output=True, timeout=60)
        assert result.returncode == 2 and result.stderr.strip(), (path, result.returncode, result.stderr)
print("Headless model, bytes, filtering, lifecycle and error checks passed")
