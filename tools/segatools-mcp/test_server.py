#!/usr/bin/env python3
"""Unit and end-to-end tests for segatools-mcp (stdlib unittest only)."""

import json
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any, Dict, List, Tuple

SERVER_DIR = Path(__file__).resolve().parent
if str(SERVER_DIR) not in sys.path:
    sys.path.insert(0, str(SERVER_DIR))

import server  # noqa: E402


SAMPLE_EXAMPLE_INI = """\
; Example template comment
[vfs]
amfs=amfs
option=option
appdata=appdata

[dns]
default=127.0.0.1

[keychip]
id=A69E-01A88888888

[gpio]
dipsw1=1
dipsw2=1
dipsw3=1

[chuniio]
path=chuniio-mux.dll

[brokenithm]
udp=1
udpPort=52468
webServer=0
port=4420
;bindLocalOnly=0

[aimeio]
path=aimeio-mux.dll

[aime]
enable=1
;ledBroadcast=1
"""


class _MockBrokenithmState:
    def __init__(self) -> None:
        self.requests: List[Tuple[str, Dict[str, List[str]], Dict[str, str]]] = []
        # Exact log formats emitted by brokenithm.c:3939,4215 and board/sg-nfc.c:457,948,950,973
        self.logs_payload: Dict[str, Any] = {
            "available": True,
            "nextSeq": 7,
            "lines": [
                {"seq": 1, "text": "Brokenithm USB: Received CRD - Read: 1, Type: 1, ID: 012E456789ABCDEF0123"},
                {"seq": 2, "text": "Brokenithm: Received CRD - Read: 1, Type: 0, ID: AABBCCDDEEFF00112233"},
                {"seq": 3, "text": "NFC: FeliCa card detected (IDm: 012e456789abcdef)"},
                {"seq": 4, "text": "NFC: FeliCa card detected (Minime Access Code: 30829412345678901234)"},
                {"seq": 5, "text": "NFC: Real Access Code: 99998888777766665555"},
                {"seq": 6, "text": "NFC: Read uid deadbeef block 1"},
            ],
        }


def _make_handler(state: _MockBrokenithmState):
    class MockHandler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            return

        def do_GET(self):
            parsed = urllib.parse.urlsplit(self.path)
            params = urllib.parse.parse_qs(parsed.query)
            headers = {k.lower(): v for k, v in self.headers.items()}
            state.requests.append((parsed.path, params, headers))

            if parsed.path in ("/api/remote/system", "/api/remote/network"):
                if headers.get("x-brokenithm-remote") != "1":
                    self._send(403, "text/plain; charset=utf-8", "Missing X-Brokenithm-Remote header")
                    return
                self._send(200, "text/plain; charset=utf-8", "OK")
                return

            if parsed.path in (
                "/api/remote/plugin-command",
                "/api/remote/reader-command",
                "/api/remote/card-command",
                "/api/remote/screen-resize",
            ):
                self._send(200, "text/plain; charset=utf-8", "OK")
                return

            if parsed.path == "/api/remote/logs":
                self._send(200, "application/json; charset=utf-8", json.dumps(state.logs_payload))
                return

            if parsed.path == "/api/remote/state":
                payload = {
                    "network": {
                        "udpEnabled": True,
                        "udpPort": 52468,
                        "iosEnabled": False,
                        "webEnabled": True,
                        "webPort": 4420,
                        "dirty": False,
                        "status": "Running",
                    },
                    "gameStatus": "Shared memory connected",
                    "versionText": "test",
                    "reader": {
                        "available": True,
                        "activePresent": True,
                        "activeLabel": "FeliCa",
                        "activePrimary": "012E456789ABCDEF",
                        "activeSecondary": "AABBCCDDEEFF0011",
                        "felicaMinimeAccessCode": "30829412345678901234",
                        "felicaRealAccessCode": "99998888777766665555",
                        "message": "FeliCa card detected (IDm: 012e456789abcdef)",
                        "statusText": "OK 30829412345678901234",
                        "lastHex": "DEADBEEFCAFEBABE0123",
                        "readerLed": "00FF88",
                        "controls": [
                            {"id": 1, "label": "Card ID", "text": "012E456789ABCDEF0123"},
                        ],
                    },
                    "screenResize": {"available": True, "enable": False, "scaleX": 1.0, "scaleY": 1.0},
                    "plugin": {"available": True, "provider": "chuniio-mux", "title": "Mux", "items": []},
                }
                self._send(200, "application/json; charset=utf-8", json.dumps(payload))
                return

            if parsed.path == "/api/judgement/data":
                payload = {"critical": 100, "justice": 5, "attack": 0, "miss": 0, "status": "ok"}
                self._send(200, "application/json; charset=utf-8", json.dumps(payload))
                return

            if parsed.path == "/api/billboard/state":
                payload = {
                    "readerLed": "00FF88",
                    "slider": ["000000"] * 32,
                    "touch": [0] * 16,
                    "air": [0] * 6,
                    "cab": {"available": True, "left": [], "right": []},
                }
                self._send(200, "application/json; charset=utf-8", json.dumps(payload))
                return

            self._send(404, "text/plain; charset=utf-8", "Not found")

        def _send(self, code: int, content_type: str, body: str):
            raw = body.encode("utf-8")
            self.send_response(code)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(raw)))
            self.end_headers()
            self.wfile.write(raw)

    return MockHandler


class TestConfigTools(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.game_dir = Path(self.tmp.name)
        (self.game_dir / "segatools.example.ini").write_text(SAMPLE_EXAMPLE_INI, encoding="utf-8")
        (self.game_dir / "chuniio-mux.dll").write_bytes(b"")
        (self.game_dir / "aimeio-mux.dll").write_bytes(b"")
        (self.game_dir / "amfs").mkdir()
        (self.game_dir / "option").mkdir()
        (self.game_dir / "appdata").mkdir()

    def tearDown(self):
        self.tmp.cleanup()

    def test_inspect_merge_diagnostics_and_win32_bool_semantics(self):
        (self.game_dir / "segatools_custom.ini").write_text(
            "[gpio]\ndipsw2=0\ndipsw3=1\n\n"
            "[brokenithm]\nwebServer=1\nbindLocalOnly=true\n",
            encoding="utf-8",
        )
        (self.game_dir / "segatools.ini").write_text(SAMPLE_EXAMPLE_INI, encoding="utf-8")

        res = server.tool_inspect_config({"game_dir": str(self.game_dir)})
        self.assertEqual(res["effective"]["brokenithm"]["webServer"], "1")
        codes = {d["code"] for d in res["diagnostics"]}
        # B5: bindLocalOnly=true parses as 0 in Win32 GetPrivateProfileIntW -> MUST report LAN exposed + warning!
        self.assertIn("NON_NUMERIC_BOOL_VALUE", codes)
        self.assertIn("BROKENITHM_LAN_EXPOSED", codes)
        self.assertIn("BROKENITHM_UDP_LAN_EXPOSED", codes)
        self.assertIn("AIMEIO_UDP_40121_EXPOSED", codes)
        self.assertIn("DIPSW_MISMATCH", codes)
        self.assertIn("DEFAULT_KEYCHIP_ID", codes)
        self.assertIn("DEFAULT_DNS", codes)
        self.assertIn("AIME_LED_BROADCAST_ON", codes)
        self.assertIn("CHUNIIO_MUX_MISSING_SUBDLLS", codes)
        self.assertIn("AIMEIO_MUX_MISSING_SUBDLLS", codes)
        self.assertIn("RUNTIME_INI_DRIFT", codes)

    def test_localhost_dns_not_flagged_as_ps1_prompt(self):
        (self.game_dir / "segatools_custom.ini").write_text(
            "[dns]\ndefault=localhost\n[keychip]\nid=A69E-01A12345678\n",
            encoding="utf-8",
        )
        res = server.tool_inspect_config({"game_dir": str(self.game_dir)})
        codes = {d["code"] for d in res["diagnostics"]}
        self.assertNotIn("DEFAULT_DNS", codes)
        self.assertIn("LOCALHOST_DNS", codes)

    def test_set_custom_config_preserves_comments_deduplicates_and_normalizes_bool(self):
        example_before = (self.game_dir / "segatools.example.ini").read_bytes()
        custom_path = self.game_dir / "segatools_custom.ini"
        custom_path.write_text(
            "; User header comment\n"
            "[brokenithm]\n"
            "; keep this comment\n"
            "webServer=0 ; first\n"
            "webServer=0 ; second\n"
            "[BROKENITHM]\n"
            "webServer=0 ; last\n"
            "# another comment\n",
            encoding="utf-8",
        )

        # B3: update last occurrence across duplicate sections & remove earlier duplicates
        r1 = server.tool_set_custom_config(
            {"game_dir": str(self.game_dir), "section": "brokenithm", "key": "webServer", "value": "true"}
        )
        self.assertEqual(r1["action"], "updated")
        self.assertEqual(r1["new_value"], "1")
        self.assertEqual(r1["normalized_from"], "true")
        self.assertEqual(r1["removed_duplicates"], 2)

        inspected = server.tool_inspect_config({"game_dir": str(self.game_dir)})
        self.assertEqual(inspected["effective"]["brokenithm"]["webServer"], "1 ; last")
        diag_codes = {d["code"] for d in inspected["diagnostics"]}
        self.assertNotIn("NON_NUMERIC_BOOL_VALUE", diag_codes)
        self.assertNotIn("TRAILING_CHARS_INT_VALUE", diag_codes)

        content = custom_path.read_text(encoding="utf-8")
        self.assertIn("; User header comment", content)
        self.assertIn("; keep this comment", content)
        self.assertIn("webServer=1 ; last", content)
        self.assertNotIn("webServer=0 ; first", content)
        self.assertIn("# another comment", content)
        self.assertEqual((self.game_dir / "segatools.example.ini").read_bytes(), example_before)

    def test_set_custom_config_creates_utf8_bom_and_refuses_corrupting_ansi_or_utf16(self):
        # New file gets UTF-8 BOM (PowerShell 5.1 Get-Content compatibility)
        res = server.tool_set_custom_config(
            {"game_dir": str(self.game_dir), "section": "window", "key": "chusanTitle", "value": "中文标题"}
        )
        self.assertTrue(res["created_file"])
        self.assertEqual(res["encoding"], "utf-8-bom")
        raw_new = (self.game_dir / "segatools_custom.ini").read_bytes()
        self.assertTrue(raw_new.startswith(b"\xef\xbb\xbf"))
        self.assertIn("中文标题", raw_new[3:].decode("utf-8"))

        # Existing UTF-16LE with BOM is preserved cleanly
        u16_path = self.game_dir / "segatools_custom.ini"
        u16_path.write_bytes(b"\xff\xfe" + "[dns]\r\ndefault=127.0.0.1\r\n".encode("utf-16-le"))
        r_u16 = server.tool_set_custom_config(
            {"game_dir": str(self.game_dir), "section": "dns", "key": "default", "value": "srv.example.invalid"}
        )
        self.assertEqual(r_u16["encoding"], "utf-16-le-bom")
        raw_u16 = u16_path.read_bytes()
        self.assertTrue(raw_u16.startswith(b"\xff\xfe"))
        self.assertIn("srv.example.invalid", raw_u16[2:].decode("utf-16-le"))

        # Existing ANSI/GBK file is refused without overwriting
        gbk_bytes = "; 中文注释\n[dns]\ndefault=127.0.0.1\n".encode("gbk")
        u16_path.write_bytes(gbk_bytes)
        with self.assertRaises(server.McpToolError):
            server.tool_set_custom_config(
                {"game_dir": str(self.game_dir), "section": "dns", "key": "default", "value": "srv.example.invalid"}
            )
        self.assertEqual(u16_path.read_bytes(), gbk_bytes)

        # Existing BOM-less UTF-8 file upgrades to UTF-8 BOM when writing non-ASCII text
        u16_path.write_bytes("[window]\nchusanTitle=English\n".encode("utf-8"))
        r_up = server.tool_set_custom_config(
            {"game_dir": str(self.game_dir), "section": "window", "key": "chusanTitle", "value": "中文标题"}
        )
        self.assertEqual(r_up["encoding"], "utf-8-bom")
        self.assertTrue(r_up["encoding_upgraded"])
        raw_up = u16_path.read_bytes()
        self.assertTrue(raw_up.startswith(b"\xef\xbb\xbf"))
        self.assertIn("中文标题", raw_up[3:].decode("utf-8"))

        # String keys drop inline comments on write; inspect_config warns if present
        u16_path.write_bytes("[dns]\ndefault=1.2.3.4 ; my server\n".encode("utf-8"))
        insp_str = server.tool_inspect_config({"game_dir": str(self.game_dir)})
        self.assertIn("INLINE_COMMENT_IN_STRING_VALUE", {d["code"] for d in insp_str["diagnostics"]})
        server.tool_set_custom_config(
            {"game_dir": str(self.game_dir), "section": "dns", "key": "default", "value": "5.6.7.8"}
        )
        self.assertEqual(u16_path.read_text(encoding="utf-8"), "[dns]\ndefault=5.6.7.8\n")

    def test_path_traversal_and_ini_injection_rejected(self):
        with self.assertRaises(server.McpToolError):
            server._safe_child_ini(self.game_dir.resolve(), "../evil.ini")
        with self.assertRaises(server.McpToolError):
            server._safe_child_ini(self.game_dir.resolve(), "..\\evil.ini")
        with self.assertRaises(server.McpToolError):
            server.tool_set_custom_config(
                {"game_dir": str(self.game_dir), "section": "bad]\n[evil", "key": "x", "value": "1"}
            )
        with self.assertRaises(server.McpToolError):
            server.tool_set_custom_config(
                {"game_dir": str(self.game_dir), "section": "dns", "key": "[evil]", "value": "1"}
            )
        with self.assertRaises(server.McpToolError):
            server.tool_set_custom_config(
                {"game_dir": str(self.game_dir), "section": "dns", "key": "default", "value": "1\n[evil]"}
            )
        with self.assertRaises(server.McpToolError):
            server.tool_inspect_config({"game_dir": str(self.game_dir / "nonexistent")})


class TestSecurityAndRedaction(unittest.TestCase):
    def test_redact_real_c_log_formats(self):
        sample = (
            "Brokenithm USB: Received CRD - Read: 1, Type: 1, ID: 012E456789ABCDEF0123\n"
            "Brokenithm: Received CRD - Read: 1, Type: 0, ID: AABBCCDDEEFF00112233\n"
            "NFC: FeliCa card detected (IDm: 012e456789abcdef)\n"
            "NFC: FeliCa card detected (Minime Access Code: 30829412345678901234)\n"
            "NFC: Real Access Code: 99998888777766665555\n"
            "NFC: Read uid deadbeef block 1\n"
            "port=4420 color=#00FF88"
        )
        redacted = server.redact_sensitive_text(sample)
        for secret in (
            "012E456789ABCDEF0123",
            "AABBCCDDEEFF00112233",
            "012e456789abcdef",
            "30829412345678901234",
            "99998888777766665555",
            "deadbeef",
        ):
            self.assertNotIn(secret, redacted)
        self.assertIn("port=4420", redacted)
        self.assertIn("color=#00FF88", redacted)

    def test_ssrf_url_validation_including_leading_zeros(self):
        for url in (
            "http://127.0.0.1:4420",
            "http://localhost:4420/",
            "http://10.0.0.5:4420",
            "http://172.16.12.34:4420",
            "http://192.168.1.50:4420",
            "http://[::1]:4420",
        ):
            self.assertTrue(server._validate_base_url(url).startswith("http://"))

        for bad in (
            "https://127.0.0.1:4420",
            "http://8.8.8.8:4420",
            "http://010.8.8.8:4420",
            "http://127.0.0.01:4420",
            "http://169.254.169.254/latest/meta-data",
            "http://0.0.0.0:4420",
            "http://example.com:4420",
            "file:///etc/passwd",
            "http://user:pass@127.0.0.1:4420",
            "http://127.0.0.1:4420?foo=bar",
        ):
            with self.assertRaises(server.McpToolError, msg=f"Should reject {bad}"):
                server._validate_base_url(bad)


class TestMockHttpLiveTools(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.state = _MockBrokenithmState()
        cls.httpd = ThreadingHTTPServer(("127.0.0.1", 0), _make_handler(cls.state))
        cls.port = cls.httpd.server_address[1]
        cls.base_url = f"http://127.0.0.1:{cls.port}"
        cls.thread = threading.Thread(target=cls.httpd.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls):
        cls.httpd.shutdown()
        cls.httpd.server_close()

    def setUp(self):
        self.state.requests.clear()

    def test_get_game_logs_redact_cards_default_false_and_true(self):
        res_raw = server.tool_get_game_logs({"base_url": self.base_url})
        self.assertTrue(res_raw["available"])
        self.assertFalse(res_raw["redactCards"])
        self.assertEqual(res_raw["redactedLines"], 0)
        joined_raw = "\n".join(line["text"] for line in res_raw["lines"])
        self.assertIn("012E456789ABCDEF0123", joined_raw)
        self.assertIn("012e456789abcdef", joined_raw)
        self.assertEqual(self.state.requests[-1][2].get("x-brokenithm-remote"), "1")

        # Strict boolean type enforcement (string "false" must error!)
        with self.assertRaises(server.McpToolError):
            server.tool_get_game_logs({"base_url": self.base_url, "redact_cards": "false"})

        res_redacted = server.tool_get_game_logs({"base_url": self.base_url, "redact_cards": True})
        self.assertTrue(res_redacted["redactCards"])
        self.assertEqual(res_redacted["redactedLines"], 6)
        joined = "\n".join(line["text"] for line in res_redacted["lines"])
        for secret in (
            "012E456789ABCDEF0123",
            "AABBCCDDEEFF00112233",
            "012e456789abcdef",
            "30829412345678901234",
            "99998888777766665555",
            "deadbeef",
        ):
            self.assertNotIn(secret, joined)

        res2 = server.tool_get_game_logs({"base_url": self.base_url, "since_seq": 5, "redact_cards": True})
        self.assertEqual(res2["lineCount"], 2)

    def test_get_live_status_redact_cards_and_strict_booleans(self):
        with self.assertRaises(server.McpToolError):
            server.tool_get_live_status({"base_url": self.base_url, "include_remote": "true"})

        res_raw = server.tool_get_live_status({"base_url": self.base_url})
        self.assertEqual(res_raw["remote"]["reader"]["activePrimary"], "012E456789ABCDEF")
        self.assertEqual(res_raw["remote"]["reader"]["controls"][0]["text"], "012E456789ABCDEF0123")

        res = server.tool_get_live_status({"base_url": self.base_url, "redact_cards": True})
        r = res["remote"]["reader"]
        self.assertEqual(r["felicaMinimeAccessCode"], "[REDACTED_ACCESS_CODE]")
        self.assertEqual(r["felicaRealAccessCode"], "[REDACTED_ACCESS_CODE]")
        self.assertEqual(r["activePrimary"], "[REDACTED_CARD_ID]")
        self.assertEqual(r["activeSecondary"], "[REDACTED_CARD_ID]")
        self.assertEqual(r["lastHex"], "[REDACTED_CARD_ID]")
        self.assertNotIn("012e456789abcdef", r["message"])
        self.assertNotIn("30829412345678901234", r["statusText"])
        self.assertNotIn("012E456789ABCDEF0123", r["controls"][0]["text"])

    def test_send_remote_action_strict_confirm_and_card_clear(self):
        # String "false" MUST NOT bypass confirm=true!
        for bad_confirm in (False, "false", "true", 1, None):
            with self.assertRaises(server.McpToolError):
                server.tool_send_remote_action(
                    {"base_url": self.base_url, "action_type": "system", "action": "restart", "confirm": bad_confirm}
                )
        # Disabling web requires confirm=true even without apply=true (blocks two-step bypass)
        with self.assertRaises(server.McpToolError):
            server.tool_send_remote_action(
                {"base_url": self.base_url, "action_type": "network", "toggle": "web", "value": 0, "apply": True}
            )
        with self.assertRaises(server.McpToolError):
            server.tool_send_remote_action(
                {"base_url": self.base_url, "action_type": "network", "toggle": "web", "value": 0}
            )
        self.assertEqual(len(self.state.requests), 0)

        # Confirmed restart
        r_restart = server.tool_send_remote_action(
            {"base_url": self.base_url, "action_type": "system", "action": "restart", "confirm": True}
        )
        self.assertTrue(r_restart["ok"])
        self.assertEqual(self.state.requests[-1][2].get("x-brokenithm-remote"), "1")

        # Confirmed web disable
        r_web = server.tool_send_remote_action(
            {
                "base_url": self.base_url,
                "action_type": "network",
                "toggle": "web",
                "value": 0,
                "apply": True,
                "confirm": True,
            }
        )
        self.assertTrue(r_web["ok"])

        # card_type=9 (CLEAR)
        r_clear = server.tool_send_remote_action(
            {"base_url": self.base_url, "action_type": "card", "card_type": 9}
        )
        self.assertTrue(r_clear["ok"])
        self.assertEqual(self.state.requests[-1][1]["type"], ["9"])

        # screen_resize rejects string booleans
        with self.assertRaises(server.McpToolError):
            server.tool_send_remote_action(
                {"base_url": self.base_url, "action_type": "screen_resize", "enable": "false"}
            )


class TestStdioMcpProtocol(unittest.TestCase):
    def test_protocol_version_negotiation_and_notification_with_id(self):
        # Known version echoed
        r1 = server.handle_message(
            {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-03-26"}}
        )
        self.assertEqual(r1["result"]["protocolVersion"], "2025-03-26")
        # Unknown version falls back to latest supported
        r2 = server.handle_message(
            {"jsonrpc": "2.0", "id": 2, "method": "initialize", "params": {"protocolVersion": "9999-01-01"}}
        )
        self.assertEqual(r2["result"]["protocolVersion"], server.LATEST_PROTOCOL_VERSION)
        # Notification with id returns error
        r3 = server.handle_message({"jsonrpc": "2.0", "id": 3, "method": "notifications/initialized"})
        self.assertIn("error", r3)

    def test_ndjson_stdio_roundtrip(self):
        requests = [
            {"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2024-11-05"}},
            {"jsonrpc": "2.0", "method": "notifications/initialized"},
            {"jsonrpc": "2.0", "id": 2, "method": "ping"},
            {"jsonrpc": "2.0", "id": 3, "method": "tools/list"},
            {
                "jsonrpc": "2.0",
                "id": 4,
                "method": "tools/call",
                "params": {"name": "list_obs_urls", "arguments": {"base_url": "http://127.0.0.1:4420"}},
            },
            {
                "jsonrpc": "2.0",
                "id": 5,
                "method": "tools/call",
                "params": {"name": "get_game_logs", "arguments": {"base_url": "http://8.8.8.8:4420"}},
            },
        ]
        stdin_data = "\n".join(json.dumps(r) for r in requests) + "\n"
        proc = subprocess.run(
            [sys.executable, "-B", str(SERVER_DIR / "server.py")],
            input=stdin_data.encode("utf-8"),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=10,
            check=True,
        )
        lines = [ln for ln in proc.stdout.decode("utf-8").splitlines() if ln.strip()]
        self.assertEqual(len(lines), 5)
        responses = [json.loads(ln) for ln in lines]
        self.assertEqual(responses[0]["result"]["serverInfo"]["name"], "segatools-mcp")
        self.assertFalse(responses[3]["result"]["isError"])
        self.assertTrue(responses[4]["result"]["isError"])

    def test_content_length_framing_and_bounds_check(self):
        bad_neg = b"Content-Length: -5\r\n\r\n"
        good_req = json.dumps({"jsonrpc": "2.0", "id": 42, "method": "ping"}).encode("utf-8")
        good_framed = f"Content-Length: {len(good_req)}\r\n\r\n".encode("ascii") + good_req
        proc = subprocess.run(
            [sys.executable, "-B", str(SERVER_DIR / "server.py")],
            input=bad_neg + good_framed,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            timeout=10,
            check=True,
        )
        # First response is -32700 error for negative Content-Length, second is id=42 ping OK
        parts = proc.stdout.split(b"Content-Length: ")
        self.assertEqual(len(parts), 3)
        first = json.loads(parts[1].split(b"\r\n\r\n", 1)[1])
        second = json.loads(parts[2].split(b"\r\n\r\n", 1)[1])
        self.assertEqual(first["error"]["code"], -32700)
        self.assertEqual(second["id"], 42)
        self.assertEqual(second["result"], {})


if __name__ == "__main__":
    unittest.main()
