#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare ptyshark models, CLI validation, and follow-worker IPC with tshark."""
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

FRONTEND = ""
PROD_FRONTEND = ""
TSHARK = ""
CAPTURES = Path()


class PtysharkModelTestCase(unittest.TestCase):
    def setUp(self) -> None:
        self._tmp = tempfile.TemporaryDirectory(prefix="ptyshark-model-test-")
        self.tmpdir = Path(self._tmp.name)
        self.env = dict(os.environ, WIRESHARK_CONFIG_DIR=str(self.tmpdir))
        for key in ("DISPLAY", "WAYLAND_DISPLAY", "QT_QPA_PLATFORM", "PTYSHARK_LOG", "WIRESHARK_DATA_DIR"):
            self.env.pop(key, None)

    def tearDown(self) -> None:
        self._tmp.cleanup()

    def run_binary(self, binary: str, *args: str, input_text: str | None = None, timeout: int = 60,
                   extra_env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
        env = dict(self.env)
        if extra_env:
            env.update(extra_env)
        return subprocess.run(
            [binary, *args],
            input=input_text,
            env=env,
            text=True,
            encoding="utf-8",
            capture_output=True,
            timeout=timeout,
        )

    def run_frontend(self, *args: str, input_text: str | None = None, timeout: int = 60,
                     extra_env: dict[str, str] | None = None) -> subprocess.CompletedProcess[str]:
        return self.run_binary(FRONTEND, *args, input_text=input_text, timeout=timeout, extra_env=extra_env)

    def inspect(self, path: Path, *args: str) -> dict:
        result = self.run_frontend("-r", str(path), "--inspect", *args)
        self.assertEqual(result.returncode, 0, result.stderr)
        return json.loads(result.stdout)


class TestCliValidation(PtysharkModelTestCase):
    def test_version_and_help(self) -> None:
        for flag in ("-v", "--version"):
            ver = self.run_frontend(flag, timeout=30)
            self.assertEqual(ver.returncode, 0, (flag, ver.stderr))
            self.assertIn("ptyshark", ver.stdout)

        help_res = self.run_frontend("--help", timeout=30)
        self.assertEqual(help_res.returncode, 0, help_res.stderr)
        for hidden in ("--inspect", "--follow-worker", "--benchmark", "--exercise"):
            self.assertNotIn(hidden, help_res.stdout)

    def test_positional_and_conflict(self) -> None:
        positional = self.run_frontend(str(CAPTURES / "dhcp.pcap"), "--inspect", timeout=30)
        self.assertEqual(positional.returncode, 0, positional.stderr)
        self.assertEqual(json.loads(positional.stdout)["count"], 4)

        conflict = self.run_frontend("-r", str(CAPTURES / "dhcp.pcap"), str(CAPTURES / "dhcp.pcap"),
                                     "--inspect", timeout=30)
        self.assertEqual(conflict.returncode, 2)

    def test_symlink_log_refused(self) -> None:
        symlink_target = self.tmpdir / "symlink-target.log"
        symlink_log = self.tmpdir / "symlink.log"
        try:
            symlink_log.symlink_to(symlink_target)
        except OSError:
            self.skipTest("Platform does not permit unprivileged symlinks")
        sym_res = self.run_frontend("--log-file", str(symlink_log), "--inspect", timeout=30)
        self.assertEqual(sym_res.returncode, 2)
        self.assertFalse(symlink_target.exists())

    def test_early_return_error_logging(self) -> None:
        cases = (
            ("inspect", ["--inspect"], None, "Missing -r with --inspect"),
            ("row", ["--row", "invalid"], None, "Invalid --row"),
            ("worker", ["--follow-worker"], "invalid\n", "Invalid follow-worker initialization message"),
            ("color", ["--color-mode", "neon", "-r", str(CAPTURES / "dhcp.pcap"), "--inspect"], None,
             "Invalid --color-mode"),
            ("count-without-iface", ["-c", "10", "--inspect", "-r", str(CAPTURES / "dhcp.pcap")], None, "require -i"),
        )
        for name, args, stdin_data, diagnostic in cases:
            with self.subTest(case=name):
                error_log = self.tmpdir / f"{name}-error.log"
                result = self.run_frontend("--log-file", str(error_log), *args, input_text=stdin_data, timeout=30)
                self.assertEqual(result.returncode, 2, (name, result.returncode, result.stderr))
                self.assertIn(diagnostic, error_log.read_text(encoding="utf-8"))

    def test_malformed_and_missing_captures(self) -> None:
        empty = self.tmpdir / "empty.pcap"
        empty.write_bytes(struct.pack("<IHHIIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 1))
        self.assertEqual(self.inspect(empty, "--exercise")["count"], 0)

        malformed = self.tmpdir / "malformed.pcap"
        malformed.write_bytes(b"not a capture")
        truncated = self.tmpdir / "truncated.pcap"
        truncated.write_bytes((CAPTURES / "dhcp.pcap").read_bytes()[:-10])

        for path, args in (
            (self.tmpdir / "missing.pcap", []),
            (malformed, []),
            (truncated, []),
            (CAPTURES / "dhcp.pcap", ["-Y", "ip == ("]),
        ):
            with self.subTest(path=path.name, args=args):
                res = self.run_frontend("-r", str(path), "--inspect", *args)
                self.assertEqual(res.returncode, 2)
                self.assertTrue(res.stderr.strip())

    def test_production_binary_cli_and_worker(self) -> None:
        if not PROD_FRONTEND:
            self.skipTest("Production ptyshark binary not provided")

        ver = self.run_binary(PROD_FRONTEND, "--version", timeout=30)
        self.assertEqual(ver.returncode, 0, ver.stderr)
        self.assertIn("ptyshark", ver.stdout)
        self.assertIn("Wireshark", ver.stdout)

        help_res = self.run_binary(PROD_FRONTEND, "--help", timeout=30)
        self.assertEqual(help_res.returncode, 0, help_res.stderr)
        self.assertNotIn("--inspect", help_res.stdout)
        self.assertNotIn("--follow-worker", help_res.stdout)

        # Production binary must reject test-harness-only --inspect flag
        bad_inspect = self.run_binary(PROD_FRONTEND, "--inspect", "-r", str(CAPTURES / "dhcp.pcap"), timeout=30)
        self.assertNotEqual(bad_inspect.returncode, 0)

        # Production binary error handling & stdin-init --follow-worker
        bad_color = self.run_binary(PROD_FRONTEND, "--color-mode", "neon", "-D", timeout=30)
        self.assertEqual(bad_color.returncode, 2)

        http_count = self.inspect(CAPTURES / "http.pcap")["count"]
        worker_stdin = (
            json.dumps({"action": "init", "path": str(CAPTURES / "http.pcap"), "frames": http_count}) + "\n"
            + json.dumps({"request": 1, "proto": "HTTP", "stream": 0, "direction": 0, "format": 0}) + "\n"
        )
        worker = self.run_binary(PROD_FRONTEND, "--follow-worker", input_text=worker_stdin, timeout=30)
        self.assertEqual(worker.returncode, 0, worker.stderr)
        replies = [json.loads(line) for line in worker.stdout.splitlines()]
        self.assertEqual(len(replies), 1)
        self.assertTrue(replies[0]["data"]["valid"])
        self.assertEqual(replies[0]["data"]["proto"], "HTTP")


class TestTsharkParity(PtysharkModelTestCase):
    def test_packet_counts_trees_and_bytes(self) -> None:
        if not TSHARK or TSHARK == "NONE":
            self.skipTest("tshark not built (PTYSHARK_BUILD_TSHARK=OFF)")
        for filename in ("dhcp.pcap", "dhcp.pcapng", "http.pcap", "dns_port.pcap"):
            with self.subTest(capture=filename):
                path = CAPTURES / filename
                data = self.inspect(path, "--exercise")
                reference = subprocess.run(
                    [TSHARK, "-n", "-r", str(path), "-T", "fields", "-e", "frame.number"],
                    env=self.env, text=True, encoding="utf-8", capture_output=True, check=True,
                ).stdout.splitlines()
                self.assertEqual(data["count"], len(reference))
                self.assertEqual([row["frame"] for row in data["rows"]], [int(n) for n in reference[:256]])

                selected = min(2, len(reference))
                expression = f"frame.number == {selected}"
                filtered = self.inspect(path, "-Y", expression)
                self.assertEqual(filtered["count"], 1)
                self.assertEqual(filtered["rows"][0]["frame"], selected)

                raw = subprocess.run(
                    [TSHARK, "-n", "-r", str(path), "-Y", expression, "-T", "jsonraw"],
                    env=self.env, text=True, encoding="utf-8", capture_output=True, check=True,
                )
                self.assertEqual(filtered["bytes"], json.loads(raw.stdout)[0]["_source"]["layers"]["frame_raw"][0])
                self.assertTrue(any(f"Frame {selected}:" in node["label"] for node in filtered["tree"]))
                self.assertTrue(any("Internet Protocol" in node["label"] for node in filtered["tree"]))

                none = self.inspect(path, "-Y", "frame.number == 0")
                self.assertEqual(none["count"], 0)
                self.assertEqual(none["tree"], [])
                self.assertEqual(none["bytes"], "")

    def test_stream_detection(self) -> None:
        http_data = self.inspect(CAPTURES / "http.pcap")
        self.assertEqual(http_data["selected_stream"], "tcp.stream eq 0")
        self.assertEqual(http_data["selected_stream_id"], 0)
        self.assertEqual(http_data["selected_stream_proto"], "HTTP")
        self.assertEqual(http_data["available_follow_protocols"][:2], ["HTTP", "TCP"])

        dns_0 = self.inspect(CAPTURES / "dns_port.pcap", "--row", "0")
        self.assertEqual(dns_0["selected_stream"], "udp.stream eq 0")
        self.assertEqual(dns_0["selected_stream_id"], 0)
        self.assertEqual(dns_0["selected_stream_proto"], "UDP")

        dns_2 = self.inspect(CAPTURES / "dns_port.pcap", "--row", "2")
        self.assertEqual(dns_2["selected_stream"], "udp.stream eq 1")
        self.assertEqual(dns_2["selected_stream_id"], 1)
        self.assertEqual(dns_2["selected_stream_proto"], "UDP")


class TestFollowStreamAndWorker(PtysharkModelTestCase):
    _shared_tmp: tempfile.TemporaryDirectory[str] | None = None
    _large_capture: Path = Path()

    @classmethod
    def setUpClass(cls) -> None:
        super().setUpClass()
        cls._shared_tmp = tempfile.TemporaryDirectory(prefix="ptyshark-large-cap-")
        cls._large_capture = Path(cls._shared_tmp.name) / "large-follow.pcap"
        subprocess.run(
            [sys.executable, str(Path(__file__).with_name("make_capture.py")),
             str(cls._large_capture), "--packets", "100000"],
            check=True,
        )

    @classmethod
    def tearDownClass(cls) -> None:
        if cls._shared_tmp is not None:
            cls._shared_tmp.cleanup()
            cls._shared_tmp = None
        super().tearDownClass()

    def _make_large_capture(self) -> Path:
        return self._large_capture

    def test_large_capture_bounded_preview_and_runner_cancellation(self) -> None:
        large = self._make_large_capture()
        followed = self.inspect(large, "--inspect-follow")
        self.assertLess(followed["follow_updates"], 1000)
        for key in ("follow", "follow_hex"):
            stream = followed[key]
            self.assertTrue(stream["valid"])
            self.assertTrue(stream["truncated"])
            self.assertEqual(stream["maxLines"], 5000)
            self.assertEqual(stream["totalBytes"], 800000)
            self.assertEqual(len(stream["lines"]), 5000)
            self.assertNotIn("Stream truncated", stream["lines"][-1]["text"])
            self.assertTrue(all(len(line["text"]) <= 120 for line in stream["lines"]))

        follow_log = self.tmpdir / "follow.log"
        artifacts = self.tmpdir / "follow-artifacts"
        scenario = self.run_frontend(
            "-r", str(large),
            timeout=30,
            extra_env={
                "QMLTUI_RUNNER_SCRIPT": str(Path(__file__).with_name("follow_large.js")),
                "QMLTUI_RUNNER_ARTIFACT_DIR": str(artifacts),
                "QMLTUI_RUNNER_COLUMNS": "120",
                "QMLTUI_RUNNER_ROWS": "32",
                "QMLTUI_RUNNER_TIMEOUT_MS": "15000",
                "PTYSHARK_LOG": str(follow_log),
            },
        )
        result_path = artifacts / "result.json"
        self.assertTrue(
            result_path.exists(),
            f"Runner exited without writing result.json (rc={scenario.returncode}):\n"
            f"stdout:\n{scenario.stdout}\nstderr:\n{scenario.stderr}",
        )
        scenario_result = json.loads(result_path.read_text(encoding="utf-8"))
        self.assertEqual(scenario.returncode, 0, scenario_result)
        self.assertEqual(scenario_result["status"], "passed", scenario_result)

        session_log = follow_log.read_text(encoding="utf-8")
        self.assertEqual(session_log.count("=== ptyshark session started at "), 1, session_log)
        self.assertNotIn("Destroyed while process", session_log)
        for message in ("Wireshark Terminal UI started", "Wireshark Terminal UI stopped"):
            self.assertNotIn(message, session_log)
            self.assertNotIn(message, scenario.stderr)

    def test_persistent_and_incremental_worker_ipc(self) -> None:
        large = self._make_large_capture()

        def worker_stdin(path: Path | str, frames: int, cmds: list[dict]) -> str:
            init_msg = {"action": "init", "path": str(path), "frames": frames}
            return "".join(json.dumps(m) + "\n" for m in [init_msg, *cmds])

        # Immediate stdin EOF exits cleanly without reading the capture.
        eof_worker = self.run_frontend("--follow-worker", input_text="", timeout=30)
        self.assertEqual(eof_worker.returncode, 0, eof_worker.stderr)
        self.assertEqual(eof_worker.stdout, "")

        commands = [{"request": n + 1, "proto": "UDP", "stream": 0, "direction": 0, "format": n} for n in range(2)]
        worker = self.run_frontend(
            "--follow-worker",
            input_text=worker_stdin(large, 20, commands),
            timeout=30,
        )
        self.assertEqual(worker.returncode, 0, worker.stderr)
        replies = [json.loads(line) for line in worker.stdout.splitlines()]
        self.assertEqual([r["request"] for r in replies], [1, 2])
        self.assertTrue(all(r["data"]["valid"] and r["data"]["totalBytes"] == 160 for r in replies))
        self.assertTrue(replies[1]["data"]["lines"][0]["text"].startswith("00000000"))

        live_commands = [
            {"request": 1, "proto": "UDP", "stream": 0, "direction": 0, "format": 0, "frames": 20},
            {"request": 2, "proto": "UDP", "stream": 0, "direction": 0, "format": 0, "frames": 50},
            {"request": 3, "proto": "UDP", "stream": 1, "direction": 0, "format": 0, "frames": 50},
        ]
        live_worker = self.run_frontend(
            "--follow-worker",
            input_text=worker_stdin(large, 20, live_commands),
            timeout=30,
        )
        self.assertEqual(live_worker.returncode, 0, live_worker.stderr)
        live_replies = [json.loads(line) for line in live_worker.stdout.splitlines()]
        self.assertEqual(live_replies[0]["data"]["totalBytes"], 160)
        self.assertEqual(live_replies[1]["data"]["totalBytes"], 400)
        self.assertEqual(live_replies[2]["data"]["totalBytes"], 400)
        self.assertEqual(live_replies[2]["data"]["streamId"], 1)

        dns_worker = self.run_frontend(
            "--follow-worker",
            input_text=worker_stdin(CAPTURES / "dns_port.pcap", 2, [
                {"request": 1, "proto": "UDP", "stream": 1, "direction": 0, "format": 0, "frames": 2},
                {"request": 2, "proto": "UDP", "stream": 1, "direction": 0, "format": 0, "frames": 4},
            ]),
            timeout=30,
        )
        self.assertEqual(dns_worker.returncode, 0, dns_worker.stderr)
        dns_replies = [json.loads(line) for line in dns_worker.stdout.splitlines()]
        self.assertEqual(dns_replies[0]["data"]["streamId"], 0)
        self.assertEqual(dns_replies[0]["data"]["streamCount"], 1)
        self.assertEqual(dns_replies[1]["data"]["streamId"], 1)
        self.assertEqual(dns_replies[1]["data"]["streamCount"], 2)

        missing_worker = self.run_frontend(
            "--follow-worker",
            input_text=worker_stdin(str(large) + ".missing", 20, []),
            timeout=30,
        )
        self.assertNotEqual(missing_worker.returncode, 0)
        self.assertTrue(missing_worker.stderr.strip())

        http_reference = self.inspect(CAPTURES / "http.pcap", "--inspect-follow")
        multi_worker = self.run_frontend(
            "--follow-worker",
            input_text=worker_stdin(CAPTURES / "http.pcap", http_reference["count"], [
                {"request": 1, "proto": "HTTP", "stream": 0, "direction": 0, "format": 0},
                {"request": 2, "proto": "TCP", "stream": 0, "direction": 0, "format": 0},
            ]),
            timeout=30,
        )
        self.assertEqual(multi_worker.returncode, 0, multi_worker.stderr)
        multi_replies = [json.loads(line) for line in multi_worker.stdout.splitlines()]
        self.assertEqual(multi_replies[0]["data"], http_reference["follow"])
        self.assertTrue(multi_replies[1]["data"]["valid"])
        self.assertEqual(multi_replies[1]["data"]["proto"], "TCP")

        # Worker paging (maxLines) and full-stream export (zero truncation)
        exported_stream = self.tmpdir / "large-udp-stream.txt"
        paged_and_export_cmds = [
            {"request": 1, "proto": "UDP", "stream": 0, "direction": 0, "format": 0, "maxLines": 10000},
            {
                "request": 2,
                "action": "export",
                "proto": "UDP",
                "stream": 0,
                "direction": 0,
                "format": 0,
                "savePath": str(exported_stream),
                "allowOverwrite": False,
            },
            {
                "request": 3,
                "action": "export",
                "proto": "UDP",
                "stream": 0,
                "direction": 0,
                "format": 0,
                "savePath": str(exported_stream),
                "allowOverwrite": False,
            },
        ]
        pe_worker = self.run_frontend(
            "--follow-worker",
            input_text=worker_stdin(large, 100000, paged_and_export_cmds),
            timeout=60,
        )
        self.assertEqual(pe_worker.returncode, 0, pe_worker.stderr)
        pe_replies = [json.loads(line) for line in pe_worker.stdout.splitlines()]
        self.assertTrue(pe_replies[0]["data"]["truncated"])
        self.assertEqual(pe_replies[0]["data"]["maxLines"], 10000)
        self.assertEqual(len(pe_replies[0]["data"]["lines"]), 10000)
        self.assertEqual(pe_replies[1]["action"], "export")
        self.assertTrue(pe_replies[1]["data"]["ok"])
        self.assertEqual(pe_replies[1]["data"]["bytes"], 800000)
        self.assertEqual(exported_stream.stat().st_size, 800000)
        self.assertFalse(pe_replies[2]["data"]["ok"])
        self.assertTrue(pe_replies[2]["data"]["exists"])

        # CLI validation: -w/--write requires -i/--interface
        bad_write = self.run_frontend("-w", str(self.tmpdir / "out.pcapng"), timeout=30)
        self.assertEqual(bad_write.returncode, 2)
        self.assertIn("-w/--write", bad_write.stderr)

    def test_ascii_wrapping_and_crlf(self) -> None:
        payloads = [
            b"X" * 120 + b"\r\n",
            b"X" * 119 + b"\r\r\n",
            b"\nhello\t\x00\xff\r\nlast\r",
            b"Z" * 60000,
        ]
        wrapping = self.tmpdir / "follow-wrapping.pcap"
        with wrapping.open("wb") as output:
            output.write(struct.pack("<IHHIIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 1))
            for n, payload in enumerate(payloads):
                ip = struct.pack("!BBHHHBBH4s4s", 0x45, 0, 28 + len(payload), n, 0, 64, 17, 0,
                                 bytes([192, 0, 2, 1]), bytes([192, 0, 2, 2]))
                packet = (bytes.fromhex("0200000000020200000000010800") + ip +
                          struct.pack("!HHHH", 40000, 40001, 8 + len(payload), 0) + payload)
                output.write(struct.pack("<IIII", 1700000000 + n, 0, len(packet), len(packet)))
                output.write(packet)

        expected: list[str] = []
        for payload in payloads:
            sanitized = "".join(chr(c) if c in (9, 10, 13) or 32 <= c <= 126 else "." for c in payload)
            chunks = sanitized.split("\n")
            if sanitized.endswith("\n"):
                chunks.pop()
            for chunk in chunks:
                if chunk.endswith("\r"):
                    chunk = chunk[:-1]
                # Mid-line bare CRs are sanitized to '.' so control chars never reach the terminal.
                chunk = chunk.replace("\r", ".")
                expected.extend([chunk[i:i + 120] for i in range(0, len(chunk), 120)] or [""])

        wrapping_data = self.inspect(wrapping, "--inspect-follow")["follow"]
        self.assertEqual([line["text"] for line in wrapping_data["lines"]], expected)


class TestColorModesAndSettings(PtysharkModelTestCase):
    def test_color_modes_and_alerts(self) -> None:
        auto_http = self.inspect(CAPTURES / "http.pcap")
        self.assertEqual(auto_http["color_mode"], "Auto")
        self.assertEqual(auto_http["theme"], "terminal")
        self.assertEqual(auto_http["rows"][0]["bg"], "")
        self.assertEqual(auto_http["rows"][0]["fg"], "ansi:green")

        dark_http = self.inspect(CAPTURES / "http.pcap", "--color-mode", "dark")
        self.assertEqual(dark_http["color_mode"], "Dark")
        self.assertEqual(dark_http["rows"][0]["bg"], "#2b3f20")
        self.assertEqual(dark_http["rows"][0]["fg"], "#cff3a5")

        text_http = self.inspect(CAPTURES / "http.pcap", "--color-mode", "text")
        self.assertEqual(text_http["color_mode"], "Text")
        self.assertEqual(text_http["rows"][0]["bg"], "")
        self.assertEqual(text_http["rows"][0]["fg"], "ansi:green")

        classic_http = self.inspect(CAPTURES / "http.pcap", "--color-mode", "classic")
        self.assertEqual(classic_http["color_mode"], "Classic")
        self.assertEqual(classic_http["rows"][0]["bg"], "#e4ffc7")
        self.assertEqual(classic_http["rows"][0]["fg"], "#12272e")

        off_http = self.inspect(CAPTURES / "http.pcap", "--color-mode", "off")
        self.assertEqual(off_http["color_mode"], "Off")
        self.assertEqual(off_http["rows"][0]["bg"], "")
        self.assertEqual(off_http["rows"][0]["fg"], "")

        bad_tcp = self.inspect(CAPTURES / "tcp-badsegments.pcap")
        self.assertEqual(bad_tcp["rows"][5]["bg"], "ansi:red")
        self.assertEqual(bad_tcp["rows"][5]["fg"], "ansi:brightwhite")

        bad_tcp_dark = self.inspect(CAPTURES / "tcp-badsegments.pcap", "--color-mode", "dark")
        self.assertEqual(bad_tcp_dark["rows"][5]["bg"], "#12272e")
        self.assertEqual(bad_tcp_dark["rows"][5]["fg"], "#f78787")

    def test_schema_v1_settings_persistence(self) -> None:
        settings_file = self.tmpdir / "ptyshark.ini"
        settings_file.write_text(
            "[General]\nschema_version=1\ncolor_mode=auto\ntheme=ws-dark\nlayout_preset=auto\n",
            encoding="utf-8",
        )
        dark_auto = self.inspect(CAPTURES / "http.pcap")
        self.assertEqual(dark_auto["color_mode"], "Auto")
        self.assertEqual(dark_auto["theme"], "ws-dark")
        self.assertEqual(dark_auto["rows"][0]["bg"], "#2b3f20")
        self.assertEqual(dark_auto["rows"][0]["fg"], "#cff3a5")

        dark_bad = self.inspect(CAPTURES / "tcp-badsegments.pcap")
        self.assertEqual(dark_bad["rows"][5]["bg"], "#12272e")
        self.assertEqual(dark_bad["rows"][5]["fg"], "#f78787")

        settings_file.write_text(
            "[General]\nschema_version=1\ncolor_mode=text\ntheme=ws-dark\nlayout_preset=auto\n",
            encoding="utf-8",
        )
        dark_text = self.inspect(CAPTURES / "http.pcap")
        self.assertEqual(dark_text["color_mode"], "Text")
        self.assertEqual(dark_text["theme"], "ws-dark")
        self.assertEqual(dark_text["rows"][0]["bg"], "")
        self.assertEqual(dark_text["rows"][0]["fg"], "#cff3a5")

        settings_file.write_text(
            "[General]\nschema_version=1\ncolor_mode=auto\ntheme=ws-light\nlayout_preset=tabbed\n",
            encoding="utf-8",
        )
        light_auto = self.inspect(CAPTURES / "http.pcap")
        self.assertEqual(light_auto["color_mode"], "Auto")
        self.assertEqual(light_auto["theme"], "ws-light")
        self.assertEqual(light_auto["layout_preset"], "tabbed")
        self.assertEqual(light_auto["rows"][0]["bg"], "#e4ffc7")
        self.assertEqual(light_auto["rows"][0]["fg"], "#12272e")

        settings_file.write_text(
            "[General]\nschema_version=1\ncolor_mode=text\ntheme=ws-light\nlayout_preset=tabbed\n",
            encoding="utf-8",
        )
        persisted_text = self.inspect(CAPTURES / "http.pcap")
        self.assertEqual(persisted_text["color_mode"], "Text")
        self.assertEqual(persisted_text["theme"], "ws-light")
        self.assertEqual(persisted_text["rows"][0]["bg"], "")
        self.assertNotEqual(persisted_text["rows"][0]["fg"], "")
        self.assertNotEqual(persisted_text["rows"][0]["fg"], "#cff3a5")

        settings_file.write_text(
            "[General]\nschema_version=1\ncolor_mode=classic\ntheme=terminal\nlayout_preset=columns\n",
            encoding="utf-8",
        )
        persisted_classic = self.inspect(CAPTURES / "http.pcap")
        self.assertEqual(persisted_classic["color_mode"], "Classic")
        self.assertEqual(persisted_classic["theme"], "terminal")
        self.assertEqual(persisted_classic["layout_preset"], "columns")
        self.assertEqual(persisted_classic["rows"][0]["bg"], "#e4ffc7")
        self.assertEqual(persisted_classic["rows"][0]["fg"], "#12272e")

        settings_file.write_text(
            "[General]\nschema_version=99\ncolor_mode=off\ntheme=ws-dark\n",
            encoding="utf-8",
        )
        unknown_schema = self.inspect(CAPTURES / "http.pcap")
        self.assertEqual(unknown_schema["color_mode"], "Auto")
        self.assertEqual(unknown_schema["theme"], "terminal")
        self.assertEqual(unknown_schema["layout_preset"], "auto")

        settings_file.unlink()
        default_revert = self.inspect(CAPTURES / "http.pcap")
        self.assertEqual(default_revert["color_mode"], "Auto")
        self.assertEqual(default_revert["theme"], "terminal")
        self.assertEqual(default_revert["layout_preset"], "auto")


if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit("Usage: check_models.py <ptyshark_harness> <tshark|NONE> <captures_dir> [--prod <ptyshark>] [unittest args...]")
    FRONTEND, TSHARK, _captures = sys.argv[1:4]
    CAPTURES = Path(_captures)
    rest = list(sys.argv[4:])
    if len(rest) >= 2 and rest[0] == "--prod":
        PROD_FRONTEND = rest[1]
        rest = rest[2:]
    unittest.main(argv=[sys.argv[0], *rest], verbosity=2)
