#!/usr/bin/env python3
"""Zero-dependency Python 3.9+ stdio MCP server for Segatools (CHUNITHM / Brokenithm).

All HTTP endpoints, headers, query parameters, and INI keys match the real
Segatools source:
  - chuniio/brokenithm.c
  - chuniio/brokenithm-web-obs.h
  - chuniio/brokenithm-web-shell.h
  - dist/prepare-config.ps1
  - dist/chusan/segatools.example.ini
  - chuniio/config.c, board/config.c, aimeio/aimeio.c, platform/config.c
  - util/card_overlay_ipc.h (CARD_OVERLAY_CMD_*)
"""

import ipaddress
import json
import os
import re
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

SERVER_NAME = "segatools-mcp"
SERVER_VERSION = "1.1.0"
SUPPORTED_PROTOCOL_VERSIONS = ("2024-11-05", "2025-03-26", "2025-06-18")
DEFAULT_PROTOCOL_VERSION = "2024-11-05"
LATEST_PROTOCOL_VERSION = SUPPORTED_PROTOCOL_VERSIONS[-1]
REMOTE_HEADER_NAME = "X-Brokenithm-Remote"
REMOTE_HEADER_VALUE = "1"
DEFAULT_HTTP_TIMEOUT = 5.0
MAX_RESPONSE_BYTES = 1024 * 1024  # 1 MiB
MAX_STDIO_MESSAGE_BYTES = 10 * 1024 * 1024  # 10 MiB

# Verified default DLL lists from chuniio/chuniio-mux.c and aimeio/aimeio-mux.c
DEFAULT_CHUNIIO_MUX_DLLS = [
    "chunicontroller.dll",
    "nativepassthrough.dll",
    "brokenithm.dll",
    "chuniio.dll",
]
DEFAULT_AIMEIO_MUX_DLLS = [
    "chunicontroller.dll",
    "nativepassthrough.dll",
    "aimeio.dll",
]

# Verified OBS overlay widgets from chuniio/brokenithm-web-obs.h
OBS_WIDGETS: Dict[str, Dict[str, Any]] = {
    "judgement": {
        "title": "Judgement HUD",
        "width": 540,
        "height": 150,
        "description": "Real-time J-CRIT / JUSTICE / ATTACK / MISS via SSE (/api/judgement/events) with AJC/AJ/FC badge & ratio bar.",
    },
    "input": {
        "title": "Slider & Air Visualizer",
        "width": 800,
        "height": 170,
        "description": "Live 16-lane game Slider LEDs, touch press glow, and 6-beam Air sensor indicator via SSE (/api/billboard/events).",
    },
    "cab": {
        "title": "Cabinet Billboard + Air",
        "width": 760,
        "height": 260,
        "description": "Full 11x10 cabinet billboard matrix, side Air LED towers, slider strip, and Aime reader LED via SSE (/api/billboard/events).",
    },
    "hud": {
        "title": "All-in-One Streamer Bar",
        "width": 1080,
        "height": 90,
        "description": "Compact horizontal dock combining Reader LED, AJ/FC badge, judgements, and live slider/Air bar.",
    },
}

# Known Win32 GetPrivateProfileIntW boolean (0/1) INI keys
BOOLEAN_INI_KEYS = {
    ("brokenithm", "udp"),
    ("brokenithm", "ios"),
    ("brokenithm", "webserver"),
    ("brokenithm", "bindlocalonly"),
    ("aime", "ledbroadcast"),
    ("aime", "aimegen"),
    ("aime", "felicagen"),
    ("vfs", "enable"),
    ("netenv", "enable"),
    ("led", "enable"),
    ("led", "cabledoutputpipe"),
    ("led", "cabledoutputserial"),
    ("led", "controllerledoutputpipe"),
    ("led", "controllerledoutputserial"),
    ("led", "controllerledoutputopenithm"),
    ("io4", "enable"),
    ("io4", "foreground"),
    ("io4", "foregroundkeyboardonly"),
    ("io4", "passthrough"),
    ("gpio", "dipsw1"),
    ("gpio", "dipsw2"),
    ("gpio", "dipsw3"),
    ("gfx", "windowed"),
    ("gfx", "framed"),
    ("gfx", "resizable"),
    ("gfx", "borderless_windowed"),
    ("gfx", "dxvk"),
    ("overlay", "enable"),
    ("screenresize", "enable"),
    ("screenresize", "linearfilter"),
    ("screenresize", "keepaspect"),
    ("ewf", "enable"),
    ("ewf", "full"),
    ("epay", "enable"),
    ("epay", "hook"),
    ("vfd", "enable"),
    ("vfd", "utfconversion"),
}

SAFE_SYSTEM_ACTIONS = ("coin", "card", "test", "service", "testservice")
DESTRUCTIVE_SYSTEM_ACTIONS = ("restart", "exit")
ALL_SYSTEM_ACTIONS = SAFE_SYSTEM_ACTIONS + DESTRUCTIVE_SYSTEM_ACTIONS
NETWORK_TOGGLES = ("udp", "ios", "web")

# RFC1918 + loopback + IPv6 ULA only (explicitly excludes link-local 169.254.0.0/16 & fe80::/10)
ALLOWED_IP_NETWORKS = (
    ipaddress.ip_network("127.0.0.0/8"),
    ipaddress.ip_network("10.0.0.0/8"),
    ipaddress.ip_network("172.16.0.0/12"),
    ipaddress.ip_network("192.168.0.0/16"),
    ipaddress.ip_network("::1/128"),
    ipaddress.ip_network("fc00::/7"),
)

# Real C log card ID redaction patterns:
# - brokenithm.c:3939,4215: "Received CRD - Read: %d, Type: %d, ID: %02X...%02X" (20 hex chars)
# - board/sg-nfc.c:948:     "NFC: FeliCa card detected (IDm: %016llx)" (16 hex chars)
# - board/sg-nfc.c:950:     "NFC: FeliCa card detected (Minime Access Code: %s)"
# - board/sg-nfc.c:457:     "NFC: Real Access Code: %s"
# - board/sg-nfc.c:973:     "Read uid %08x block %i"
_RECEIVED_CRD_RE = re.compile(
    r"(?i)(Received\s+CRD\s*-\s*Read:\s*\d+\s*,\s*Type:\s*\d+\s*,\s*ID:\s*)[0-9A-Fa-f]+"
)
_FELICA_IDM_RE = re.compile(
    r"(?i)(\bIDm\s*:\s*)[0-9A-Fa-f]+"
)
_LABELED_ACCESS_CODE_RE = re.compile(
    r"(?i)((?:Minime|Real)?\s*Access\s+Code\s*:\s*)[0-9A-Za-z][0-9A-Za-z\s-]*"
)
_MIFARE_UID_RE = re.compile(
    r"(?i)(\bRead\s+uid\s+)[0-9A-Fa-f]+(\s+block\b)"
)
_LEGACY_CRD_RE = re.compile(
    r"(?i)\bCRD\s*:\s*(?:[0-9A-Fa-f]{4}(?:[ -][0-9A-Fa-f]{4})+|[0-9A-Za-z_-]+)"
)
_ACCESS_CODE_RE = re.compile(
    r"(?<!\d)(?:\d{20}|\d{4}(?:[\s-]\d{4}){4})(?!\d)"
)
_STANDALONE_CARD_HEX_RE = re.compile(
    r"(?<![0-9A-Fa-f])[0-9A-Fa-f]{16}(?:[0-9A-Fa-f]{4})?(?![0-9A-Fa-f])"
)

_LEADING_INT_RE = re.compile(r"^\s*([+-]?\d+)")
_SECTION_RE = re.compile(r"^\s*\[([^\[\]]+)\]\s*$")
_KEYVAL_RE = re.compile(r"^(\s*)([^;#\[\r\n=][^=\r\n]*?)(\s*=\s*)(.*?)(\r?\n)?$")
_DRIVE_LETTER_RE = re.compile(r"^([A-Za-z]):[\\/]")


class McpToolError(ValueError):
    """Domain/validation error returned to the MCP client with isError=True."""


class _NoRedirectHandler(urllib.request.HTTPRedirectHandler):
    """Disable HTTP redirects so SSRF validation cannot be bypassed."""

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        raise McpToolError(f"Refusing HTTP redirect ({code}) from Brokenithm endpoint.")


_HTTP_OPENER = urllib.request.build_opener(_NoRedirectHandler())


def _require_optional_bool(args: Dict[str, Any], name: str, default: bool = False) -> bool:
    """Strictly parse an optional JSON boolean (never coerces strings like 'false' to True)."""
    if name not in args or args[name] is None:
        return default
    val = args[name]
    if not isinstance(val, bool):
        raise McpToolError(f"{name} must be a JSON boolean (true or false), got {type(val).__name__}.")
    return val


def redact_sensitive_text(text: str, redact_hex_tokens: bool = False) -> str:
    """Redact real Segatools card IDs, IDm, UID, CRD, and 20-digit Access Codes."""
    if not text:
        return text
    redacted = _RECEIVED_CRD_RE.sub(r"\1[REDACTED_CARD_ID]", text)
    redacted = _FELICA_IDM_RE.sub(r"\1[REDACTED_IDM]", redacted)
    redacted = _LABELED_ACCESS_CODE_RE.sub(r"\1[REDACTED_ACCESS_CODE]", redacted)
    redacted = _MIFARE_UID_RE.sub(r"\1[REDACTED_UID]\2", redacted)
    redacted = _LEGACY_CRD_RE.sub("CRD:[REDACTED]", redacted)
    redacted = _ACCESS_CODE_RE.sub("[REDACTED_ACCESS_CODE]", redacted)
    if redact_hex_tokens:
        redacted = _STANDALONE_CARD_HEX_RE.sub("[REDACTED_CARD_ID]", redacted)
    return redacted


def _has_leading_zero_ipv4_octet(hostname: str) -> bool:
    """Reject ambiguous octal-style IPv4 literals such as 010.8.8.8 (CVE-2021-29921)."""
    parts = hostname.split(".")
    if len(parts) != 4:
        return False
    return any(p.isdigit() and len(p) > 1 and p.startswith("0") for p in parts)


def _validate_base_url(base_url: str) -> str:
    """Allow only http:// URLs targeting localhost, loopback, or private RFC1918/ULA LAN IPs."""
    if not isinstance(base_url, str) or not base_url.strip():
        raise McpToolError("base_url must be a non-empty http:// URL.")

    raw = base_url.strip()
    if any(ch in raw for ch in ("\r", "\n", "\x00")):
        raise McpToolError("base_url contains invalid control characters.")

    parsed = urllib.parse.urlsplit(raw)
    if parsed.scheme.lower() != "http":
        raise McpToolError(f"Only http:// URLs are allowed (got {parsed.scheme!r}).")

    if parsed.username is not None or parsed.password is not None:
        raise McpToolError("base_url must not include embedded credentials.")

    if parsed.query or parsed.fragment:
        raise McpToolError("base_url must not include query string or fragment.")

    hostname = parsed.hostname
    if not hostname:
        raise McpToolError("base_url is missing a valid hostname.")

    host_lower = hostname.lower()
    if host_lower != "localhost":
        if _has_leading_zero_ipv4_octet(hostname):
            raise McpToolError(
                f"Refusing IPv4 address with leading zero octet {hostname!r} (ambiguous octal parsing)."
            )
        try:
            ip = ipaddress.ip_address(hostname)
        except ValueError as exc:
            raise McpToolError(
                f"Refusing non-local/non-IP hostname {hostname!r} to prevent SSRF. "
                "Use localhost, 127.0.0.1, or a private LAN IP (10.x / 172.16-31.x / 192.168.x)."
            ) from exc

        if not any(ip in net for net in ALLOWED_IP_NETWORKS):
            raise McpToolError(
                f"Refusing non-private IP address {ip} to prevent SSRF. "
                "Only loopback and private RFC1918 LAN addresses are allowed."
            )

    try:
        port = parsed.port
    except ValueError as exc:
        raise McpToolError("base_url contains an invalid port.") from exc

    if port is not None and not (1 <= port <= 65535):
        raise McpToolError(f"Port must be between 1 and 65535 (got {port}).")

    host_display = f"[{hostname}]" if ":" in hostname else hostname
    netloc = f"{host_display}:{port}" if port is not None else host_display
    path = parsed.path.rstrip("/")
    return urllib.parse.urlunsplit(("http", netloc, path, "", ""))


def _http_get(
    base_url: str,
    path: str,
    params: Optional[Dict[str, Any]] = None,
    timeout: float = DEFAULT_HTTP_TIMEOUT,
) -> Tuple[int, str, str]:
    """Perform a GET request to a validated Brokenithm URL with X-Brokenithm-Remote: 1."""
    validated_base = _validate_base_url(base_url)
    if not path.startswith("/"):
        path = "/" + path

    query = ""
    if params:
        filtered = {k: str(v) for k, v in params.items() if v is not None}
        if filtered:
            query = urllib.parse.urlencode(filtered)

    url = validated_base + path + (f"?{query}" if query else "")
    req = urllib.request.Request(
        url,
        method="GET",
        headers={
            REMOTE_HEADER_NAME: REMOTE_HEADER_VALUE,
            "Cache-Control": "no-store",
            "Accept": "application/json, text/plain, */*",
        },
    )

    try:
        with _HTTP_OPENER.open(req, timeout=timeout) as resp:
            status = getattr(resp, "status", resp.getcode())
            content_type = resp.headers.get("Content-Type", "")
            body_bytes = resp.read(MAX_RESPONSE_BYTES + 1)
            if len(body_bytes) > MAX_RESPONSE_BYTES:
                raise McpToolError("Response exceeded maximum allowed size (1 MiB).")
            return status, content_type, body_bytes.decode("utf-8", errors="replace")
    except urllib.error.HTTPError as exc:
        body_bytes = exc.read(65536) if hasattr(exc, "read") else b""
        body_text = body_bytes.decode("utf-8", errors="replace")
        return exc.code, exc.headers.get("Content-Type", "") if exc.headers else "", body_text
    except urllib.error.URLError as exc:
        raise McpToolError(f"Failed to connect to {validated_base}{path}: {exc.reason}") from exc
    except OSError as exc:
        raise McpToolError(f"Network error contacting {validated_base}{path}: {exc}") from exc


def _http_get_json(
    base_url: str,
    path: str,
    params: Optional[Dict[str, Any]] = None,
    timeout: float = DEFAULT_HTTP_TIMEOUT,
    redact_cards: bool = False,
) -> Tuple[int, Any]:
    status, _ctype, body = _http_get(base_url, path, params=params, timeout=timeout)
    if status >= 400:
        err_text = body.strip()
        if redact_cards:
            err_text = redact_sensitive_text(err_text, redact_hex_tokens=True)
        raise McpToolError(f"HTTP {status} from {path}: {err_text}")
    try:
        return status, json.loads(body)
    except json.JSONDecodeError as exc:
        raise McpToolError(f"Invalid JSON returned from {path}: {exc}") from exc


def _validate_game_dir(game_dir: str) -> Path:
    if not isinstance(game_dir, str) or not game_dir.strip():
        raise McpToolError("game_dir must be a non-empty directory path.")
    if "\x00" in game_dir:
        raise McpToolError("game_dir contains null byte.")

    raw_path = Path(game_dir.strip())
    if not raw_path.exists():
        raise McpToolError(f"game_dir does not exist: {game_dir}")
    if not raw_path.is_dir():
        raise McpToolError(f"game_dir is not a directory: {game_dir}")

    return raw_path.resolve(strict=True)


def _safe_child_ini(game_dir_resolved: Path, filename: str) -> Path:
    if not filename or any(sep in filename for sep in ("/", "\\", "..")) or "\x00" in filename:
        raise McpToolError(f"Invalid config filename: {filename!r}")

    candidate = game_dir_resolved / filename
    if candidate.is_symlink():
        raise McpToolError(f"Refusing to access symlinked file: {filename}")

    resolved = candidate.resolve(strict=False)
    try:
        resolved.relative_to(game_dir_resolved)
    except ValueError as exc:
        raise McpToolError(f"Path traversal detected for {filename!r}.") from exc

    if resolved.parent != game_dir_resolved or resolved.name.lower() != filename.lower():
        raise McpToolError(f"Path traversal detected for {filename!r}.")

    return resolved


def _decode_ini_bytes_strict(raw: bytes, filename: str) -> Tuple[str, str]:
    """Strictly decode INI bytes preserving original encoding metadata.

    Returns (text, encoding_id) where encoding_id is one of:
    'utf-8-bom', 'utf-8', 'utf-16-le-bom', 'utf-16-be-bom'.
    Refuses ANSI/GBK or BOM-less UTF-16 so write-back never corrupts user files.
    """
    if raw.startswith(b"\xef\xbb\xbf"):
        try:
            return raw[3:].decode("utf-8", errors="strict"), "utf-8-bom"
        except UnicodeDecodeError as exc:
            raise McpToolError(f"{filename} has a UTF-8 BOM but invalid UTF-8 bytes: {exc}") from exc

    if raw.startswith(b"\xff\xfe"):
        try:
            return raw[2:].decode("utf-16-le", errors="strict"), "utf-16-le-bom"
        except UnicodeDecodeError as exc:
            raise McpToolError(f"{filename} has a UTF-16LE BOM but invalid UTF-16LE bytes: {exc}") from exc

    if raw.startswith(b"\xfe\xff"):
        try:
            return raw[2:].decode("utf-16-be", errors="strict"), "utf-16-be-bom"
        except UnicodeDecodeError as exc:
            raise McpToolError(f"{filename} has a UTF-16BE BOM but invalid UTF-16BE bytes: {exc}") from exc

    if b"\x00" in raw:
        raise McpToolError(
            f"Refusing to modify {filename}: detected null bytes without UTF-16 BOM. "
            "Please convert the file to UTF-8 with BOM before editing."
        )

    try:
        return raw.decode("utf-8", errors="strict"), "utf-8"
    except UnicodeDecodeError as exc:
        raise McpToolError(
            f"Refusing to modify {filename}: file is not valid UTF-8 (likely ANSI/GBK). "
            "Convert it to UTF-8 with BOM first to avoid corrupting non-ASCII text."
        ) from exc


def _encode_ini_text(text: str, encoding_id: str) -> bytes:
    if encoding_id == "utf-8-bom":
        return b"\xef\xbb\xbf" + text.encode("utf-8")
    if encoding_id == "utf-16-le-bom":
        return b"\xff\xfe" + text.encode("utf-16-le")
    if encoding_id == "utf-16-be-bom":
        return b"\xfe\xff" + text.encode("utf-16-be")
    return text.encode("utf-8")


def _read_ini_text_for_inspect(path: Path) -> Tuple[str, Optional[str]]:
    """Read INI text for read-only inspection, reporting encoding warnings if non-UTF-8."""
    raw = path.read_bytes()
    try:
        text, _enc = _decode_ini_bytes_strict(raw, path.name)
        return text, None
    except McpToolError:
        for fallback in ("gb18030", "latin-1"):
            try:
                return raw.decode(fallback, errors="strict"), (
                    f"{path.name} is not UTF-8 (decoded read-only as {fallback}). "
                    "set_custom_config will refuse to rewrite non-UTF-8 files."
                )
            except UnicodeDecodeError:
                continue
        return raw.decode("utf-8", errors="replace"), f"{path.name} had undecodable bytes."


def _parse_ini_text(text: str) -> Dict[str, Dict[str, str]]:
    """Parse an INI string preserving exact key case & matching prepare-config.ps1 rules."""
    result: Dict[str, Dict[str, str]] = {}
    section: Optional[str] = None
    section_keys_lower: Dict[str, Dict[str, str]] = {}

    for raw_line in text.splitlines():
        stripped = raw_line.strip()
        if not stripped or stripped.startswith(";") or stripped.startswith("#"):
            continue

        if stripped.startswith("[") and stripped.endswith("]"):
            sec_name = stripped[1:-1].strip()
            if sec_name:
                existing = next((s for s in result if s.lower() == sec_name.lower()), None)
                section = existing if existing is not None else sec_name
                if section not in result:
                    result[section] = {}
                    section_keys_lower[section] = {}
            continue

        if section is None:
            continue

        eq_idx = raw_line.find("=")
        if eq_idx < 0:
            continue

        key = raw_line[:eq_idx].strip()
        if not key or key.startswith(";") or key.startswith("#") or key.startswith("["):
            continue

        value = raw_line[eq_idx + 1 :].strip()
        key_low = key.lower()
        prev_key = section_keys_lower[section].get(key_low)
        if prev_key is not None and prev_key != key:
            del result[section][prev_key]
        result[section][key] = value
        section_keys_lower[section][key_low] = key

    return result


def _parse_ini_file(path: Path) -> Tuple[Dict[str, Dict[str, str]], Optional[str]]:
    if not path.is_file():
        return {}, None
    text, warning = _read_ini_text_for_inspect(path)
    return _parse_ini_text(text), warning


def _merge_ini(
    base: Dict[str, Dict[str, str]],
    override: Dict[str, Dict[str, str]],
) -> Tuple[Dict[str, Dict[str, str]], List[Dict[str, str]]]:
    merged: Dict[str, Dict[str, str]] = {
        sec: dict(entries) for sec, entries in base.items()
    }
    overrides: List[Dict[str, str]] = []

    for sec, entries in override.items():
        target_sec = next((s for s in merged if s.lower() == sec.lower()), sec)
        if target_sec not in merged:
            merged[target_sec] = {}

        for key, val in entries.items():
            target_key = next((k for k in merged[target_sec] if k.lower() == key.lower()), key)
            base_val = merged[target_sec].get(target_key)
            if target_key != key:
                del merged[target_sec][target_key]
            merged[target_sec][key] = val
            overrides.append(
                {
                    "section": target_sec,
                    "key": key,
                    "base_value": base_val if base_val is not None else "",
                    "override_value": val,
                }
            )

    return merged, overrides


def _get_ini_value(
    data: Dict[str, Dict[str, str]],
    section: str,
    key: str,
    default: Optional[str] = None,
) -> Optional[str]:
    for sec, entries in data.items():
        if sec.lower() == section.lower():
            for k, v in entries.items():
                if k.lower() == key.lower():
                    return v
    return default


def _get_ini_section(
    data: Dict[str, Dict[str, str]],
    section: str,
) -> Dict[str, str]:
    for sec, entries in data.items():
        if sec.lower() == section.lower():
            return entries
    return {}


def _parse_win32_ini_int(value: Optional[str], default: int = 0) -> Tuple[int, bool]:
    """Match Win32 GetPrivateProfileIntW semantics: leading decimal integer or 0.

    Returns (parsed_value, is_valid_numeric).
    """
    if value is None:
        return default, True
    stripped = value.strip()
    if stripped == "":
        return default, True
    m = _LEADING_INT_RE.match(stripped)
    if not m:
        return 0, False
    try:
        return int(m.group(1), 10), True
    except ValueError:
        return 0, False


def _ini_bool(value: Optional[str], default: int = 0) -> bool:
    num, _ok = _parse_win32_ini_int(value, default=default)
    return num != 0


def _extract_mux_dlls(
    effective: Dict[str, Dict[str, str]],
    mux_section: str,
    defaults: List[str],
) -> Tuple[List[str], bool]:
    sec = _get_ini_section(effective, mux_section)
    configured: List[str] = []
    for i in range(1, 17):
        val = None
        target = f"dll{i}"
        for k, v in sec.items():
            if k.lower() == target:
                val = v.strip()
                break
        if val:
            configured.append(val)
    if configured:
        return configured, True
    return list(defaults), False


def _resolve_dll_exists(game_dir: Path, dll_path: str) -> Tuple[bool, str]:
    p = Path(dll_path)
    if p.is_absolute():
        return p.is_file(), str(p)
    candidate = game_dir / dll_path
    return candidate.is_file(), str(candidate)


def _run_diagnostics(
    game_dir: Path,
    effective: Dict[str, Dict[str, str]],
    files_info: Dict[str, Any],
    runtime_diff: List[Dict[str, str]],
    encoding_warnings: List[str],
) -> List[Dict[str, str]]:
    diagnostics: List[Dict[str, str]] = []

    def add(severity: str, code: str, message: str) -> None:
        diagnostics.append({"severity": severity, "code": code, "message": message})

    for warn in encoding_warnings:
        add("warning", "INI_ENCODING_WARNING", warn)

    if not files_info["example_exists"]:
        add("error", "MISSING_EXAMPLE_INI", "segatools.example.ini was not found in game_dir.")

    if runtime_diff:
        add(
            "warning",
            "RUNTIME_INI_DRIFT",
            f"segatools.ini differs from example+custom merge on {len(runtime_diff)} key(s). "
            "prepare-config.ps1 regenerates segatools.ini from segatools.example.ini + segatools_custom.ini on launch.",
        )

    # Warn on non-numeric values in Win32 GetPrivateProfileIntW boolean keys (e.g. "true" parses as 0!)
    # and warn on inline "; comment" / "# comment" inside string keys (read verbatim by ps1 / Win32).
    for sec, entries in effective.items():
        for key, val in entries.items():
            if not val.strip():
                continue
            if _is_numeric_or_bool_ini_key(sec, key):
                if (sec.lower(), key.lower()) in BOOLEAN_INI_KEYS:
                    num, valid = _parse_win32_ini_int(val, default=0)
                    if not valid:
                        add(
                            "warning",
                            "NON_NUMERIC_BOOL_VALUE",
                            f"[{sec}] {key}={val!r} is non-numeric; Windows GetPrivateProfileIntW reads it as 0! Use '1' or '0'.",
                        )
                    elif not re.fullmatch(r"\s*[+-]?\d+(?:\s+[;#].*)?\s*", val):
                        add(
                            "warning",
                            "TRAILING_CHARS_INT_VALUE",
                            f"[{sec}] {key}={val!r} has trailing characters; Windows GetPrivateProfileIntW parses it as {num}.",
                        )
            elif re.search(r"\s+[;#]", val):
                add(
                    "warning",
                    "INLINE_COMMENT_IN_STRING_VALUE",
                    f"[{sec}] {key}={val!r} contains an inline comment marker; prepare-config.ps1 and GetPrivateProfileString include it verbatim as part of the value.",
                )

    # [keychip] id & [dns] default (prepare-config.ps1:287 checks empty or 127.0.0.1)
    keychip_id = (_get_ini_value(effective, "keychip", "id", "") or "").strip()
    dns_default = (_get_ini_value(effective, "dns", "default", "") or "").strip()
    if not keychip_id or keychip_id == "A69E-01A88888888":
        add(
            "warning",
            "DEFAULT_KEYCHIP_ID",
            f"[keychip] id is unset or still default ({keychip_id!r}). prepare-config.ps1 will prompt on launch.",
        )
    if not dns_default or dns_default == "127.0.0.1":
        add(
            "warning",
            "DEFAULT_DNS",
            f"[dns] default is unset or 127.0.0.1 ({dns_default!r}). prepare-config.ps1 will prompt on launch.",
        )
    elif dns_default.lower() == "localhost":
        add(
            "info",
            "LOCALHOST_DNS",
            "[dns] default='localhost' passes prepare-config.ps1's guard, but Segatools/game DNS checks reject loopback addresses.",
        )

    # [gpio] dipsw2 != dipsw3
    dipsw2 = (_get_ini_value(effective, "gpio", "dipsw2", "0") or "0").strip()
    dipsw3 = (_get_ini_value(effective, "gpio", "dipsw3", "0") or "0").strip()
    if dipsw2 != dipsw3:
        add(
            "error",
            "DIPSW_MISMATCH",
            f"[gpio] dipsw2={dipsw2} does not match dipsw3={dipsw3}. "
            "dipsw2 (0=120fps, 1=60fps) and dipsw3 (0=sp, 1=cvt) must match the same cabinet profile.",
        )
    else:
        profile = "120fps/sp" if dipsw2 == "0" else ("60fps/cvt" if dipsw2 == "1" else f"{dipsw2}/{dipsw3}")
        add("info", "DIPSW_PROFILE", f"[gpio] dipsw2=dipsw3={dipsw2} ({profile}).")

    # E: drive path info
    game_dir_str = str(game_dir)
    if _DRIVE_LETTER_RE.match(game_dir_str) and game_dir_str[0].upper() == "E":
        add(
            "info",
            "GAME_ON_E_DRIVE",
            f"game_dir is on E: ({game_dir_str}). Segatools VFS protects real E:\\ paths from being hijacked by virtual AMFS (E:).",
        )

    # VFS paths & redirection0..7
    if _ini_bool(_get_ini_value(effective, "vfs", "enable", "1"), default=1):
        for vkey in ("amfs", "option", "appdata"):
            val = (_get_ini_value(effective, "vfs", vkey, "") or "").strip()
            if not val:
                sev = "warning" if vkey == "option" else "error"
                add(sev, f"VFS_{vkey.upper()}_MISSING", f"[vfs] {vkey} is empty.")
                continue
            p = Path(val)
            resolved = p if p.is_absolute() else (game_dir / p)
            if not resolved.exists():
                add(
                    "warning",
                    f"VFS_{vkey.upper()}_NOT_FOUND",
                    f"[vfs] {vkey}={val!r} does not exist on disk ({resolved}).",
                )
            if _DRIVE_LETTER_RE.match(val) and val[0].upper() == "E":
                add(
                    "info",
                    f"VFS_{vkey.upper()}_E_DRIVE",
                    f"[vfs] {vkey}={val!r} is on E:; VFS includes E: drive protection.",
                )
        for idx in range(8):
            rfrom = (_get_ini_value(effective, "vfs", f"redirection{idx}from", "") or "").strip()
            rto = (_get_ini_value(effective, "vfs", f"redirection{idx}to", "") or "").strip()
            if rfrom or rto:
                add("info", f"VFS_REDIRECTION_{idx}", f"[vfs] redirection{idx}: {rfrom!r} -> {rto!r}")

    # Missing DLLs for chuniio / chuniio-mux and aimeio / aimeio-mux
    chuniio_path = (_get_ini_value(effective, "chuniio", "path", "") or "").strip()
    if chuniio_path:
        exists, full = _resolve_dll_exists(game_dir, chuniio_path)
        if not exists:
            add("error", "CHUNIIO_DLL_MISSING", f"[chuniio] path={chuniio_path!r} not found at {full}.")
        if Path(chuniio_path).name.lower() == "chuniio-mux.dll":
            dlls, is_custom = _extract_mux_dlls(effective, "chuniio-mux", DEFAULT_CHUNIIO_MUX_DLLS)
            missing = [d for d in dlls if not _resolve_dll_exists(game_dir, d)[0]]
            if missing:
                src = "custom [chuniio-mux]" if is_custom else "default chuniio-mux"
                add(
                    "info",
                    "CHUNIIO_MUX_MISSING_SUBDLLS",
                    f"{src} sub-DLL(s) not present on disk (chuniio-mux skips missing DLLs automatically): {', '.join(missing)}",
                )

    aime_enable_num, _ = _parse_win32_ini_int(_get_ini_value(effective, "aime", "enable", "2"), default=2)
    aimeio_path = (_get_ini_value(effective, "aimeio", "path", "") or "").strip()
    if aime_enable_num != 0 and aimeio_path:
        exists, full = _resolve_dll_exists(game_dir, aimeio_path)
        if not exists:
            add("error", "AIMEIO_DLL_MISSING", f"[aimeio] path={aimeio_path!r} not found at {full}.")
        if Path(aimeio_path).name.lower() == "aimeio-mux.dll":
            dlls, is_custom = _extract_mux_dlls(effective, "aimeio-mux", DEFAULT_AIMEIO_MUX_DLLS)
            missing = [d for d in dlls if not _resolve_dll_exists(game_dir, d)[0]]
            if missing:
                src = "custom [aimeio-mux]" if is_custom else "default aimeio-mux"
                add(
                    "info",
                    "AIMEIO_MUX_MISSING_SUBDLLS",
                    f"{src} sub-DLL(s) not present on disk (aimeio-mux skips missing DLLs automatically): {', '.join(missing)}",
                )

    # Brokenithm ports, bindLocalOnly, UDP exposure
    web_server = _ini_bool(_get_ini_value(effective, "brokenithm", "webServer", "0"), default=0)
    web_port_raw = (_get_ini_value(effective, "brokenithm", "port", "4420") or "4420").strip()
    udp_enabled = _ini_bool(_get_ini_value(effective, "brokenithm", "udp", "0"), default=0)
    udp_port_raw = (_get_ini_value(effective, "brokenithm", "udpPort", "52468") or "52468").strip()
    bind_local = _ini_bool(_get_ini_value(effective, "brokenithm", "bindLocalOnly", "0"), default=0)

    for label, port_raw in (("[brokenithm] port", web_port_raw), ("[brokenithm] udpPort", udp_port_raw)):
        pnum, ok = _parse_win32_ini_int(port_raw, default=0)
        if not ok or not re.fullmatch(r"\s*\d+\s*", port_raw) or not (1 <= pnum <= 65535):
            add("error", "BROKENITHM_INVALID_PORT", f"{label}={port_raw!r} is not a valid TCP/UDP port (1-65535).")

    if web_server:
        if bind_local:
            add(
                "info",
                "BROKENITHM_LOCAL_ONLY",
                f"Brokenithm web server bound to 127.0.0.1:{web_port_raw} (bindLocalOnly=1). "
                "Note: LAN mobile web touch and Android UDP will not be able to connect.",
            )
        else:
            add(
                "warning",
                "BROKENITHM_LAN_EXPOSED",
                f"Brokenithm web server bound to 0.0.0.0:{web_port_raw} (bindLocalOnly=0). "
                "Set [brokenithm] bindLocalOnly=1 to restrict Brokenithm HTTP/UDP to localhost only.",
            )
    else:
        add(
            "info",
            "BROKENITHM_WEB_DISABLED",
            f"Brokenithm built-in web server is disabled (webServer=0, port={web_port_raw}, udp={int(udp_enabled)}, udpPort={udp_port_raw}). "
            "Enable [brokenithm] webServer=1 in segatools_custom.ini to use live status, logs, remote, and OBS tools.",
        )

    if udp_enabled and not bind_local:
        add(
            "warning",
            "BROKENITHM_UDP_LAN_EXPOSED",
            f"Brokenithm UDP input listener is enabled on 0.0.0.0:{udp_port_raw} (udp=1, bindLocalOnly=0).",
        )

    # Aime ledBroadcast & unconditional UDP 40121 card listener
    led_broadcast = _ini_bool(_get_ini_value(effective, "aime", "ledBroadcast", "1"), default=1)
    if led_broadcast:
        add(
            "info",
            "AIME_LED_BROADCAST_ON",
            "[aime] ledBroadcast=1 (default): reader LED colors broadcast over LAN UDP port 40121. Set to 0 to stop broadcasts.",
        )
    else:
        add(
            "info",
            "AIME_LED_BROADCAST_OFF",
            "[aime] ledBroadcast=0: LAN LED UDP broadcasts disabled.",
        )
    if aime_enable_num != 0:
        add(
            "info",
            "AIMEIO_UDP_40121_EXPOSED",
            "Note: aimeio's UDP 40121 card listener binds INADDR_ANY unconditionally regardless of ledBroadcast or bindLocalOnly.",
        )

    return diagnostics


def tool_inspect_config(args: Dict[str, Any]) -> Dict[str, Any]:
    game_dir = _validate_game_dir(args.get("game_dir", ""))
    example_path = _safe_child_ini(game_dir, "segatools.example.ini")
    custom_path = _safe_child_ini(game_dir, "segatools_custom.ini")
    runtime_path = _safe_child_ini(game_dir, "segatools.ini")

    files_info = {
        "game_dir": str(game_dir),
        "example_ini": str(example_path),
        "example_exists": example_path.is_file(),
        "custom_ini": str(custom_path),
        "custom_exists": custom_path.is_file(),
        "runtime_ini": str(runtime_path),
        "runtime_exists": runtime_path.is_file(),
    }

    encoding_warnings: List[str] = []
    base_data, w1 = _parse_ini_file(example_path)
    custom_data, w2 = _parse_ini_file(custom_path)
    for w in (w1, w2):
        if w:
            encoding_warnings.append(w)

    effective, custom_overrides = _merge_ini(base_data, custom_data)

    runtime_diff: List[Dict[str, str]] = []
    if runtime_path.is_file():
        runtime_data, w3 = _parse_ini_file(runtime_path)
        if w3:
            encoding_warnings.append(w3)
        all_sections: List[str] = []
        for s in list(effective.keys()) + list(runtime_data.keys()):
            if not any(existing.lower() == s.lower() for existing in all_sections):
                all_sections.append(s)
        for sec in all_sections:
            eff_sec = _get_ini_section(effective, sec)
            run_sec = _get_ini_section(runtime_data, sec)
            all_keys: List[str] = []
            for k in list(eff_sec.keys()) + list(run_sec.keys()):
                if not any(existing.lower() == k.lower() for existing in all_keys):
                    all_keys.append(k)
            for k in all_keys:
                ev = _get_ini_value(effective, sec, k)
                rv = _get_ini_value(runtime_data, sec, k)
                if ev != rv:
                    runtime_diff.append(
                        {
                            "section": sec,
                            "key": k,
                            "merged_value": ev if ev is not None else "",
                            "runtime_value": rv if rv is not None else "",
                        }
                    )

    diagnostics = _run_diagnostics(game_dir, effective, files_info, runtime_diff, encoding_warnings)

    return {
        "files": files_info,
        "overrides": custom_overrides,
        "runtime_diff": runtime_diff,
        "effective": effective,
        "diagnostics": diagnostics,
    }


def _validate_ini_token(name: str, value: str, disallow_chars: str) -> str:
    if not isinstance(value, str):
        raise McpToolError(f"{name} must be a string.")
    cleaned = value.strip()
    if not cleaned:
        raise McpToolError(f"{name} must not be empty.")
    if any(ch in cleaned for ch in disallow_chars):
        raise McpToolError(f"{name} contains disallowed characters: {value!r}")
    return cleaned


def _is_numeric_or_bool_ini_key(section: str, key: str) -> bool:
    sk = (section.lower(), key.lower())
    if sk in BOOLEAN_INI_KEYS:
        return True
    if sk in {
        ("aime", "enable"),
        ("brokenithm", "port"),
        ("brokenithm", "udpport"),
        ("led", "port"),
        ("led", "rate"),
        ("led", "serialbaud"),
        ("aimeio", "brightness"),
        ("gfx", "monitor"),
        ("overlay", "togglekey"),
        ("screenresize", "togglekey"),
        ("screenresize", "scalex"),
        ("screenresize", "scaley"),
        ("screenresize", "offsetx"),
        ("screenresize", "offsety"),
    }:
        return True
    return False


def _update_ini_text_preserving_comments(
    original_text: str,
    section: str,
    key: str,
    value: str,
    preserve_inline_comment: bool = False,
) -> Tuple[str, str, Optional[str], int]:
    """Update or insert section/key=value consistent with prepare-config.ps1 merge rules.

    - Matches ALL duplicate [section] blocks case-insensitively.
    - If active key appears multiple times across matching sections, updates the LAST
      occurrence and removes earlier duplicates.
    - Only preserves trailing inline '; comment' / '# comment' when preserve_inline_comment=True
      (numeric/boolean keys); string keys drop inline comments because GetPrivateProfileString
      and prepare-config.ps1 treat them as part of the value.
    - If key is absent, inserts into the LAST matching section.
    - If section is absent, appends a new [section] block.

    Returns (new_text, action_taken, previous_value, removed_duplicates).
    """
    newline = "\r\n" if "\r\n" in original_text else "\n"
    lines = original_text.splitlines(keepends=True)

    sec_lower = section.lower()
    key_lower = key.lower()

    matching_sections: List[Tuple[int, int]] = []
    current_start: Optional[int] = None
    current_match = False

    for idx, line in enumerate(lines):
        m = _SECTION_RE.match(line.rstrip("\r\n"))
        if m:
            if current_match and current_start is not None:
                matching_sections.append((current_start, idx))
            current_start = idx
            current_match = m.group(1).strip().lower() == sec_lower

    if current_match and current_start is not None:
        matching_sections.append((current_start, len(lines)))

    if matching_sections:
        matches: List[Tuple[int, re.Match]] = []
        for s_start, s_end in matching_sections:
            for idx in range(s_start + 1, s_end):
                km = _KEYVAL_RE.match(lines[idx])
                if km and km.group(2).strip().lower() == key_lower:
                    matches.append((idx, km))

        if matches:
            last_idx, last_m = matches[-1]
            lead, existing_key, sep, old_val, eol = last_m.groups()
            comment_suffix = ""
            if preserve_inline_comment:
                cm = re.search(r"(\s+[;#].*)$", old_val)
                if cm:
                    comment_suffix = cm.group(1)
                    old_clean = old_val[: cm.start()].strip()
                else:
                    old_clean = old_val.strip()
            else:
                old_clean = old_val.strip()
            out_eol = eol if eol else newline
            lines[last_idx] = f"{lead}{existing_key}{sep}{value}{comment_suffix}{out_eol}"

            removed = 0
            for dup_idx, _dup_m in reversed(matches[:-1]):
                del lines[dup_idx]
                removed += 1

            return "".join(lines), "updated", old_clean, removed

        last_start, last_end = matching_sections[-1]
        insert_idx = last_end
        while insert_idx > last_start + 1 and not lines[insert_idx - 1].strip():
            insert_idx -= 1

        if insert_idx > 0 and not lines[insert_idx - 1].endswith(("\n", "\r")):
            lines[insert_idx - 1] = lines[insert_idx - 1] + newline

        lines.insert(insert_idx, f"{key}={value}{newline}")
        return "".join(lines), "inserted", None, 0

    out = original_text
    if out:
        if not out.endswith(("\n", "\r")):
            out += newline
        if not out.endswith((newline + newline, "\n\n", "\r\n\r\n")):
            out += newline
    out += f"[{section}]{newline}{key}={value}{newline}"
    return out, "created_section", None, 0


def tool_set_custom_config(args: Dict[str, Any]) -> Dict[str, Any]:
    game_dir = _validate_game_dir(args.get("game_dir", ""))
    section = _validate_ini_token("section", args.get("section", ""), "[]\r\n\x00")
    key = _validate_ini_token("key", args.get("key", ""), "=\r\n\x00")
    if key.startswith((";", "#", "[")):
        raise McpToolError("key must not start with ';', '#', or '['.")

    raw_val = args.get("value", "")
    normalized_from: Optional[str] = None
    is_bool_key = (section.lower(), key.lower()) in BOOLEAN_INI_KEYS

    if isinstance(raw_val, bool):
        value = "1" if raw_val else "0"
    elif isinstance(raw_val, int):
        value = str(raw_val)
    elif isinstance(raw_val, float):
        value = str(raw_val)
    elif isinstance(raw_val, str):
        if "\r" in raw_val or "\n" in raw_val or "\x00" in raw_val:
            raise McpToolError("value must not contain newlines or null bytes.")
        if is_bool_key:
            low = raw_val.strip().lower()
            if low in ("true", "yes", "on"):
                normalized_from = raw_val
                value = "1"
            elif low in ("false", "no", "off"):
                normalized_from = raw_val
                value = "0"
            else:
                value = raw_val
        else:
            value = raw_val
    else:
        raise McpToolError("value must be a string, number, or boolean.")

    custom_path = _safe_child_ini(game_dir, "segatools_custom.ini")
    existed = custom_path.is_file()
    if existed:
        original_bytes = custom_path.read_bytes()
        original_text, encoding_id = _decode_ini_bytes_strict(original_bytes, custom_path.name)
    else:
        # New files use UTF-8 with BOM so PowerShell 5.1 Get-Content reads non-ASCII paths cleanly
        original_text = ""
        encoding_id = "utf-8-bom"

    new_text, action, previous_value, removed_duplicates = _update_ini_text_preserving_comments(
        original_text,
        section,
        key,
        value,
        preserve_inline_comment=_is_numeric_or_bool_ini_key(section, key),
    )

    encoding_upgraded = False
    if encoding_id == "utf-8" and any(ord(ch) > 127 for ch in new_text):
        encoding_id = "utf-8-bom"
        encoding_upgraded = True

    out_bytes = _encode_ini_text(new_text, encoding_id)
    fd, tmp_name = tempfile.mkstemp(prefix=".segatools_custom.tmp.", dir=str(game_dir))
    try:
        with os.fdopen(fd, "wb") as tmp_file:
            tmp_file.write(out_bytes)
            tmp_file.flush()
            os.fsync(tmp_file.fileno())
        os.replace(tmp_name, str(custom_path))
    except Exception:
        try:
            os.unlink(tmp_name)
        except OSError:
            pass
        raise

    result: Dict[str, Any] = {
        "file": str(custom_path),
        "created_file": not existed,
        "encoding": encoding_id,
        "encoding_upgraded": encoding_upgraded,
        "action": action,
        "section": section,
        "key": key,
        "previous_value": previous_value,
        "new_value": value,
        "removed_duplicates": removed_duplicates,
        "note": "segatools.example.ini was not modified. Launch start.bat (or run prepare-config.ps1) to regenerate segatools.ini.",
    }
    if encoding_upgraded:
        result["note"] += " Upgraded UTF-8 file to UTF-8 BOM for PowerShell 5.1 Get-Content compatibility."
    if normalized_from is not None:
        result["normalized_from"] = normalized_from
        result["note"] += f" Normalized boolean-like string {normalized_from!r} to {value!r} for Win32 GetPrivateProfileIntW."
    return result


def tool_get_game_logs(args: Dict[str, Any]) -> Dict[str, Any]:
    base_url = args.get("base_url", "http://127.0.0.1:4420")
    redact_cards = _require_optional_bool(args, "redact_cards", default=False)
    since_seq = args.get("since_seq")
    if since_seq is not None:
        if isinstance(since_seq, bool):
            raise McpToolError("since_seq must be an integer.")
        try:
            since_seq = int(since_seq)
        except (TypeError, ValueError) as exc:
            raise McpToolError("since_seq must be an integer.") from exc

    _status, data = _http_get_json(base_url, "/api/remote/logs", redact_cards=redact_cards)
    if not isinstance(data, dict):
        raise McpToolError("Unexpected payload from /api/remote/logs.")

    raw_lines = data.get("lines", [])
    result_lines: List[Dict[str, Any]] = []
    redaction_count = 0

    for item in raw_lines if isinstance(raw_lines, list) else []:
        if not isinstance(item, dict):
            continue
        seq = item.get("seq", 0)
        if since_seq is not None and isinstance(seq, int) and seq < since_seq:
            continue
        text = str(item.get("text", ""))
        if redact_cards:
            clean_text = redact_sensitive_text(text)
            if clean_text != text:
                redaction_count += 1
        else:
            clean_text = text
        result_lines.append({"seq": seq, "text": clean_text})

    return {
        "available": bool(data.get("available", False)),
        "nextSeq": data.get("nextSeq", 0),
        "lineCount": len(result_lines),
        "redactCards": redact_cards,
        "redactedLines": redaction_count,
        "lines": result_lines,
    }


def _sanitize_reader_state(reader: Any) -> Any:
    if not isinstance(reader, dict):
        return reader
    out = dict(reader)
    for ac_key in ("felicaMinimeAccessCode", "felicaRealAccessCode"):
        val = out.get(ac_key)
        if isinstance(val, str) and val.strip():
            out[ac_key] = "[REDACTED_ACCESS_CODE]"
    for id_key in ("activePrimary", "activeSecondary", "lastHex"):
        val = out.get(id_key)
        if isinstance(val, str) and val.strip():
            out[id_key] = "[REDACTED_CARD_ID]"
    for text_key in ("message", "statusText"):
        val = out.get(text_key)
        if isinstance(val, str) and val:
            out[text_key] = redact_sensitive_text(val, redact_hex_tokens=True)
    controls = out.get("controls")
    if isinstance(controls, list):
        clean_controls = []
        for item in controls:
            if isinstance(item, dict):
                c_copy = dict(item)
                if isinstance(c_copy.get("text"), str) and c_copy["text"]:
                    c_copy["text"] = redact_sensitive_text(c_copy["text"], redact_hex_tokens=True)
                clean_controls.append(c_copy)
            else:
                clean_controls.append(item)
        out["controls"] = clean_controls
    return out


def tool_get_live_status(args: Dict[str, Any]) -> Dict[str, Any]:
    base_url = args.get("base_url", "http://127.0.0.1:4420")
    redact_cards = _require_optional_bool(args, "redact_cards", default=False)
    include_billboard = _require_optional_bool(args, "include_billboard", default=True)
    include_judgement = _require_optional_bool(args, "include_judgement", default=True)
    include_remote = _require_optional_bool(args, "include_remote", default=True)

    result: Dict[str, Any] = {
        "base_url": _validate_base_url(base_url),
        "redactCards": redact_cards,
    }
    errors: Dict[str, str] = {}

    if include_remote:
        try:
            _s, remote = _http_get_json(base_url, "/api/remote/state", redact_cards=redact_cards)
            if redact_cards and isinstance(remote, dict) and "reader" in remote:
                remote = dict(remote)
                remote["reader"] = _sanitize_reader_state(remote["reader"])
            result["remote"] = remote
        except McpToolError as exc:
            errors["remote"] = str(exc)

    if include_judgement:
        try:
            _s, judgement = _http_get_json(base_url, "/api/judgement/data", redact_cards=redact_cards)
            result["judgement"] = judgement
        except McpToolError as exc:
            errors["judgement"] = str(exc)

    if include_billboard:
        try:
            _s, billboard = _http_get_json(base_url, "/api/billboard/state", redact_cards=redact_cards)
            result["billboard"] = billboard
        except McpToolError as exc:
            errors["billboard"] = str(exc)

    if errors:
        result["errors"] = errors
        if len(errors) == sum((include_remote, include_judgement, include_billboard)):
            raise McpToolError(f"All live status endpoints failed: {errors}")

    return result


def tool_send_remote_action(args: Dict[str, Any]) -> Dict[str, Any]:
    base_url = args.get("base_url", "http://127.0.0.1:4420")
    action_type = args.get("action_type", "")
    if not isinstance(action_type, str) or not action_type.strip():
        raise McpToolError(
            "action_type is required ('system', 'network', 'plugin', 'screen_resize', 'card', or 'reader')."
        )
    kind = action_type.strip().lower()
    # Strict boolean check: string "false" or integer 1 MUST NOT bypass confirmation!
    if "confirm" in args and args["confirm"] is not None and not isinstance(args["confirm"], bool):
        raise McpToolError("confirm must be a strict JSON boolean (true or false).")
    confirm = args.get("confirm") is True

    if kind == "system":
        action = str(args.get("action", "")).strip().lower()
        if action not in ALL_SYSTEM_ACTIONS:
            raise McpToolError(
                f"Invalid system action {action!r}. Expected one of: {', '.join(ALL_SYSTEM_ACTIONS)}."
            )
        if action in DESTRUCTIVE_SYSTEM_ACTIONS and not confirm:
            raise McpToolError(
                f"Refusing destructive action {action!r} without confirm=true."
            )
        path = "/api/remote/system"
        params: Dict[str, Any] = {"action": action}

    elif kind == "network":
        params = {}
        toggle = args.get("toggle")
        apply_flag = _require_optional_bool(args, "apply", default=False)
        if toggle is not None:
            t_low = str(toggle).strip().lower()
            if t_low not in NETWORK_TOGGLES:
                raise McpToolError(
                    f"Invalid network toggle {toggle!r}. Expected one of: {', '.join(NETWORK_TOGGLES)}."
                )
            params["toggle"] = t_low
            raw_v = args.get("value")
            if isinstance(raw_v, bool):
                params["value"] = 1 if raw_v else 0
            elif isinstance(raw_v, int) and raw_v in (0, 1):
                params["value"] = raw_v
            else:
                raise McpToolError("network toggle 'value' must be boolean (true/false) or integer 0/1.")
        for port_key in ("udpPort", "webPort"):
            if port_key in args and args[port_key] is not None:
                if isinstance(args[port_key], bool):
                    raise McpToolError(f"{port_key} must be an integer.")
                try:
                    port_val = int(args[port_key])
                except (TypeError, ValueError) as exc:
                    raise McpToolError(f"{port_key} must be an integer.") from exc
                if not (1 <= port_val <= 65535):
                    raise McpToolError(f"{port_key} must be between 1 and 65535.")
                params[port_key] = port_val
        if apply_flag:
            params["apply"] = 1
        if not params:
            raise McpToolError("network action requires toggle+value, udpPort, webPort, or apply.")
        if params.get("toggle") == "web" and params.get("value") == 0 and not confirm:
            raise McpToolError(
                "Refusing to disable Brokenithm web server (toggle=web, value=0) without confirm=true."
            )
        path = "/api/remote/network"

    elif kind == "plugin":
        if "id" not in args or args["id"] is None or isinstance(args["id"], bool):
            raise McpToolError("plugin action requires integer 'id'.")
        try:
            ctrl_id = int(args["id"])
        except (TypeError, ValueError) as exc:
            raise McpToolError("plugin 'id' must be an integer.") from exc
        ctrl_val = args.get("value", 1)
        if isinstance(ctrl_val, bool):
            ctrl_val = 1 if ctrl_val else 0
        try:
            ctrl_val = int(ctrl_val)
        except (TypeError, ValueError) as exc:
            raise McpToolError("plugin 'value' must be an integer.") from exc
        params = {"id": ctrl_id, "value": ctrl_val}
        if args.get("text") is not None:
            params["text"] = str(args["text"])
        path = "/api/remote/plugin-command"

    elif kind == "reader":
        if "id" not in args or args["id"] is None or isinstance(args["id"], bool):
            raise McpToolError("reader action requires integer 'id'.")
        raw_rval = args.get("value", 1)
        if isinstance(raw_rval, bool):
            raw_rval = 1 if raw_rval else 0
        try:
            ctrl_id = int(args["id"])
            ctrl_val = int(raw_rval)
        except (TypeError, ValueError) as exc:
            raise McpToolError("reader 'id' and 'value' must be integers.") from exc
        params = {"id": ctrl_id, "value": ctrl_val}
        if args.get("text") is not None:
            params["text"] = str(args["text"])
        path = "/api/remote/reader-command"

    elif kind == "card":
        if "card_type" not in args or args["card_type"] is None or isinstance(args["card_type"], bool):
            raise McpToolError("card action requires integer 'card_type' (1-9, where 9=CLEAR).")
        try:
            card_type = int(args["card_type"])
        except (TypeError, ValueError) as exc:
            raise McpToolError("card 'card_type' must be an integer (1-9).") from exc
        if not (1 <= card_type <= 9):
            raise McpToolError("card 'card_type' must be between 1 and 9 (9=CLEAR).")
        params = {"type": card_type}
        if args.get("text") is not None:
            params["text"] = str(args["text"])
        path = "/api/remote/card-command"

    elif kind == "screen_resize":
        params = {}
        for bool_key in ("enable", "keepAspect", "linearFilter", "reset"):
            if bool_key in args and args[bool_key] is not None:
                params[bool_key] = 1 if _require_optional_bool(args, bool_key) else 0
        for scale_key in ("scaleX", "scaleY"):
            if scale_key in args and args[scale_key] is not None:
                if isinstance(args[scale_key], bool):
                    raise McpToolError(f"{scale_key} must be a number.")
                try:
                    sv = float(args[scale_key])
                except (TypeError, ValueError) as exc:
                    raise McpToolError(f"{scale_key} must be a number.") from exc
                if not (0.333 <= sv <= 3.0):
                    raise McpToolError(f"{scale_key} must be between 0.333 and 3.0.")
                params[scale_key] = f"{sv:.3f}"
        for off_key in ("offsetX", "offsetY"):
            if off_key in args and args[off_key] is not None:
                if isinstance(args[off_key], bool):
                    raise McpToolError(f"{off_key} must be an integer.")
                try:
                    ov = int(args[off_key])
                except (TypeError, ValueError) as exc:
                    raise McpToolError(f"{off_key} must be an integer.") from exc
                if not (-2048 <= ov <= 2048):
                    raise McpToolError(f"{off_key} must be between -2048 and 2048.")
                params[off_key] = ov
        if not params:
            raise McpToolError(
                "screen_resize requires at least one parameter (enable, scaleX, scaleY, offsetX, offsetY, linearFilter, keepAspect, or reset)."
            )
        path = "/api/remote/screen-resize"

    else:
        raise McpToolError(
            f"Unknown action_type {action_type!r}. Expected: system, network, plugin, screen_resize, card, or reader."
        )

    status, _ctype, body = _http_get(base_url, path, params=params)
    if status >= 400:
        raise McpToolError(f"HTTP {status} from {path}: {body.strip()}")

    return {
        "ok": True,
        "status": status,
        "endpoint": path,
        "params": params,
        "response": body.strip(),
    }


def tool_list_obs_urls(args: Dict[str, Any]) -> Dict[str, Any]:
    base_url = _validate_base_url(args.get("base_url", "http://127.0.0.1:4420"))
    transparent = _require_optional_bool(args, "transparent", default=True)
    flip_y = _require_optional_bool(args, "flip_y", default=True)
    flip_x = _require_optional_bool(args, "flip_x", default=False)

    urls: List[Dict[str, Any]] = []
    for widget, meta in OBS_WIDGETS.items():
        query_items: List[Tuple[str, str]] = [("widget", widget)]
        if transparent:
            query_items.append(("transparent", "1"))
        if not flip_y:
            query_items.append(("flipY", "0"))
        if flip_x:
            query_items.append(("flipX", "1"))
        qs = urllib.parse.urlencode(query_items)
        urls.append(
            {
                "mode": widget,
                "title": meta["title"],
                "url": f"{base_url}/obs?{qs}",
                "recommended_size": {"width": meta["width"], "height": meta["height"]},
                "description": meta["description"],
            }
        )

    urls.append(
        {
            "mode": "obs_hub",
            "title": "OBS Overlays Hub",
            "url": f"{base_url}/obs",
            "recommended_size": {"width": 1200, "height": 800},
            "description": "Interactive preview page with copy buttons for all OBS widgets.",
        }
    )
    urls.append(
        {
            "mode": "billboard",
            "title": "Cabinet LEDs Billboard",
            "url": f"{base_url}/billboard",
            "recommended_size": {"width": 1280, "height": 720},
            "description": "Full-screen interactive cabinet LED billboard visualizer (up to ~120Hz SSE).",
        }
    )

    return {
        "base_url": base_url,
        "options": {"transparent": transparent, "flip_y": flip_y, "flip_x": flip_x},
        "urls": urls,
    }


TOOLS: List[Dict[str, Any]] = [
    {
        "name": "inspect_config",
        "description": (
            "Read and merge segatools.example.ini + segatools_custom.ini (and compare segatools.ini if present) "
            "in game_dir, report effective settings and overrides, and run practical diagnostics "
            "(missing mux DLLs, dipsw2 != dipsw3, non-numeric boolean values read as 0 by Win32 GetPrivateProfileIntW, "
            "E: drive protection, Brokenithm ports & bindLocalOnly, Aime ledBroadcast & UDP 40121 exposure, and VFS paths)."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "game_dir": {
                    "type": "string",
                    "description": "Absolute path to the Segatools game directory containing segatools.example.ini.",
                }
            },
            "required": ["game_dir"],
            "additionalProperties": False,
        },
    },
    {
        "name": "set_custom_config",
        "description": (
            "Safely update or insert a key in segatools_custom.ini inside game_dir, creating the file with UTF-8 BOM "
            "if needed (for PowerShell 5.1 compatibility) while preserving existing comments and formatting. "
            "Refuses non-UTF-8/BOM-less UTF-16 files to prevent corruption, deduplicates repeated keys to match "
            "prepare-config.ps1 override semantics, normalizes boolean strings on known boolean keys to 1/0, "
            "and never modifies segatools.example.ini."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "game_dir": {
                    "type": "string",
                    "description": "Absolute path to the Segatools game directory.",
                },
                "section": {
                    "type": "string",
                    "description": "INI section name without brackets (e.g. 'brokenithm', 'gpio', 'aime').",
                },
                "key": {
                    "type": "string",
                    "description": "INI key name (e.g. 'webServer', 'bindLocalOnly', 'ledBroadcast').",
                },
                "value": {
                    "type": ["string", "number", "boolean"],
                    "description": "New value to write. Booleans are serialized as 1 or 0.",
                },
            },
            "required": ["game_dir", "section", "key", "value"],
            "additionalProperties": False,
        },
    },
    {
        "name": "get_game_logs",
        "description": (
            "Fetch up to the last 40 live Segatools log lines from Brokenithm's GET /api/remote/logs endpoint "
            "(with X-Brokenithm-Remote: 1). Restricts base_url to http:// localhost or private RFC1918/ULA LAN IPs. "
            "Preserves raw logs by default for local troubleshooting (note: card IDs will be sent to the current LLM); "
            "set redact_cards=true to mask card IDs, IDm, UID, CRD, and 20-digit Access Codes before sharing."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "base_url": {
                    "type": "string",
                    "default": "http://127.0.0.1:4420",
                    "description": "Brokenithm HTTP base URL (localhost or private RFC1918 LAN IP only).",
                },
                "since_seq": {
                    "type": "integer",
                    "description": "Optional minimum log sequence number to return.",
                },
                "redact_cards": {
                    "type": "boolean",
                    "default": False,
                    "description": "Set true to mask card IDs, IDm, UID, CRD, and Access Codes (default false for local debugging).",
                },
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "get_live_status",
        "description": (
            "Query live Brokenithm status endpoints: GET /api/remote/state (network, reader, screenResize, plugin), "
            "GET /api/judgement/data (critical/justice/attack/miss), and GET /api/billboard/state (LEDs/touch/air/cab). "
            "Set redact_cards=true to mask access codes, card IDs, and controls[].text in reader state."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "base_url": {
                    "type": "string",
                    "default": "http://127.0.0.1:4420",
                    "description": "Brokenithm HTTP base URL (localhost or private RFC1918 LAN IP only).",
                },
                "include_remote": {"type": "boolean", "default": True},
                "include_judgement": {"type": "boolean", "default": True},
                "include_billboard": {"type": "boolean", "default": True},
                "redact_cards": {
                    "type": "boolean",
                    "default": False,
                    "description": "Set true to mask access codes and card IDs in reader state (default false).",
                },
            },
            "additionalProperties": False,
        },
    },
    {
        "name": "send_remote_action",
        "description": (
            "Send remote control actions to verified Brokenithm endpoints (with X-Brokenithm-Remote: 1): "
            "system (/api/remote/system), network (/api/remote/network), plugin (/api/remote/plugin-command), "
            "screen_resize (/api/remote/screen-resize), card (/api/remote/card-command, types 1-9 where 9=CLEAR), "
            "and reader (/api/remote/reader-command). Destructive actions ('restart', 'exit', and disabling the web "
            "server with toggle='web', value=0) require strict boolean confirm=true."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "base_url": {
                    "type": "string",
                    "default": "http://127.0.0.1:4420",
                    "description": "Brokenithm HTTP base URL (localhost or private RFC1918 LAN IP only).",
                },
                "action_type": {
                    "type": "string",
                    "enum": ["system", "network", "plugin", "screen_resize", "card", "reader"],
                    "description": "Category of remote action to invoke.",
                },
                "action": {
                    "type": "string",
                    "enum": list(ALL_SYSTEM_ACTIONS),
                    "description": "For action_type='system'. 'restart' and 'exit' require confirm=true.",
                },
                "confirm": {
                    "type": "boolean",
                    "default": False,
                    "description": "Strict JSON boolean required to be true for destructive actions ('restart', 'exit', disabling web).",
                },
                "toggle": {
                    "type": "string",
                    "enum": list(NETWORK_TOGGLES),
                    "description": "For action_type='network': listener to toggle.",
                },
                "value": {
                    "type": ["integer", "boolean"],
                    "description": "For 'network' toggle (0/1 or true/false), 'plugin', or 'reader' commands.",
                },
                "udpPort": {"type": "integer", "minimum": 1, "maximum": 65535},
                "webPort": {"type": "integer", "minimum": 1, "maximum": 65535},
                "apply": {"type": "boolean"},
                "id": {"type": "integer", "description": "Control ID for 'plugin' or 'reader' actions."},
                "text": {"type": "string", "description": "Optional text payload for 'plugin', 'reader', or 'card'."},
                "card_type": {
                    "type": "integer",
                    "minimum": 1,
                    "maximum": 9,
                    "description": "For action_type='card' (1=Aime, 2=FeliCa, 3=Mifare, 4=Auto, 5-7=Manual, 8=Random FeliCa, 9=CLEAR).",
                },
                "enable": {"type": "boolean"},
                "keepAspect": {"type": "boolean"},
                "linearFilter": {"type": "boolean"},
                "reset": {"type": "boolean"},
                "scaleX": {"type": "number", "minimum": 0.333, "maximum": 3.0},
                "scaleY": {"type": "number", "minimum": 0.333, "maximum": 3.0},
                "offsetX": {"type": "integer", "minimum": -2048, "maximum": 2048},
                "offsetY": {"type": "integer", "minimum": -2048, "maximum": 2048},
            },
            "required": ["action_type"],
            "additionalProperties": False,
        },
    },
    {
        "name": "list_obs_urls",
        "description": (
            "Generate ready-to-paste OBS Browser Source URLs for Brokenithm /obs modes "
            "(?widget=judgement|input|cab|hud), the /obs hub, and /billboard."
        ),
        "inputSchema": {
            "type": "object",
            "properties": {
                "base_url": {
                    "type": "string",
                    "default": "http://127.0.0.1:4420",
                    "description": "Brokenithm HTTP base URL (localhost or private RFC1918 LAN IP only).",
                },
                "transparent": {
                    "type": "boolean",
                    "default": True,
                    "description": "Append transparent=1 for transparent OBS Browser Source background.",
                },
                "flip_y": {
                    "type": "boolean",
                    "default": True,
                    "description": "Billboard Y flip (omitted when true since default is 1; flipY=0 when false).",
                },
                "flip_x": {
                    "type": "boolean",
                    "default": False,
                    "description": "Billboard X flip (appends flipX=1 when true).",
                },
            },
            "additionalProperties": False,
        },
    },
]

TOOL_DISPATCH = {
    "inspect_config": tool_inspect_config,
    "set_custom_config": tool_set_custom_config,
    "get_game_logs": tool_get_game_logs,
    "get_live_status": tool_get_live_status,
    "send_remote_action": tool_send_remote_action,
    "list_obs_urls": tool_list_obs_urls,
}


def _jsonrpc_response(req_id: Any, result: Any) -> Dict[str, Any]:
    return {"jsonrpc": "2.0", "id": req_id, "result": result}


def _jsonrpc_error(req_id: Any, code: int, message: str) -> Dict[str, Any]:
    return {"jsonrpc": "2.0", "id": req_id, "error": {"code": code, "message": message}}


def handle_message(message: Any) -> Optional[Dict[str, Any]]:
    """Handle one parsed JSON-RPC 2.0 request/notification dict."""
    if not isinstance(message, dict):
        return _jsonrpc_error(None, -32600, "Invalid Request: expected JSON object.")

    method = message.get("method")
    req_id = message.get("id")
    is_notification = "id" not in message

    if not isinstance(method, str) or message.get("jsonrpc") != "2.0":
        if is_notification:
            return None
        return _jsonrpc_error(req_id, -32600, "Invalid Request: missing jsonrpc='2.0' or method.")

    params = message.get("params")
    if params is None:
        params = {}
    if not isinstance(params, dict):
        if is_notification:
            return None
        return _jsonrpc_error(req_id, -32602, "Invalid params: expected object.")

    if method.startswith("notifications/"):
        if is_notification:
            return None
        return _jsonrpc_error(req_id, -32601, f"Notification method must not include id: {method}")

    if method == "initialize":
        client_version = params.get("protocolVersion")
        if isinstance(client_version, str) and client_version in SUPPORTED_PROTOCOL_VERSIONS:
            protocol_version = client_version
        else:
            protocol_version = LATEST_PROTOCOL_VERSION
        return _jsonrpc_response(
            req_id,
            {
                "protocolVersion": protocol_version,
                "capabilities": {"tools": {}},
                "serverInfo": {"name": SERVER_NAME, "version": SERVER_VERSION},
            },
        )

    if method == "ping":
        return _jsonrpc_response(req_id, {})

    if method == "tools/list":
        return _jsonrpc_response(req_id, {"tools": TOOLS})

    if method == "tools/call":
        name = params.get("name")
        arguments = params.get("arguments", {})
        if not isinstance(name, str) or name not in TOOL_DISPATCH:
            return _jsonrpc_error(req_id, -32602, f"Unknown tool: {name!r}")
        if arguments is None:
            arguments = {}
        if not isinstance(arguments, dict):
            return _jsonrpc_error(req_id, -32602, "Tool arguments must be an object.")

        try:
            payload = TOOL_DISPATCH[name](arguments)
            return _jsonrpc_response(
                req_id,
                {
                    "content": [
                        {
                            "type": "text",
                            "text": json.dumps(payload, ensure_ascii=False, indent=2),
                        }
                    ],
                    "isError": False,
                },
            )
        except McpToolError as exc:
            return _jsonrpc_response(
                req_id,
                {
                    "content": [{"type": "text", "text": json.dumps({"error": str(exc)}, ensure_ascii=False)}],
                    "isError": True,
                },
            )
        except Exception as exc:
            return _jsonrpc_response(
                req_id,
                {
                    "content": [
                        {
                            "type": "text",
                            "text": json.dumps({"error": f"Internal error: {exc}"}, ensure_ascii=False),
                        }
                    ],
                    "isError": True,
                },
            )

    if is_notification:
        return None
    return _jsonrpc_error(req_id, -32601, f"Method not found: {method}")


def _read_stdio_message(stream) -> Tuple[Optional[bytes], bool, bool, Optional[str]]:
    """Read one JSON-RPC message supporting both Content-Length and NDJSON framing.

    Returns (payload_bytes, framed, eof, error_msg).
    """
    while True:
        line = stream.readline()
        if not line:
            return None, False, True, None
        stripped = line.strip()
        if not stripped:
            continue

        if stripped.lower().startswith(b"content-length:"):
            try:
                content_length = int(stripped.split(b":", 1)[1].strip())
            except ValueError:
                # Drain remaining headers so the stream does not stay stuck mid-header
                while True:
                    hdr = stream.readline()
                    if not hdr or hdr in (b"\r\n", b"\n"):
                        break
                return None, True, False, "Invalid Content-Length header."

            # Drain remaining headers until blank line
            while True:
                hdr = stream.readline()
                if not hdr or hdr in (b"\r\n", b"\n"):
                    break

            if content_length <= 0 or content_length > MAX_STDIO_MESSAGE_BYTES:
                # Consume declared body only when safe (positive and within cap)
                return None, True, False, (
                    f"Content-Length out of allowed range (1..{MAX_STDIO_MESSAGE_BYTES}): {content_length}"
                )

            body = stream.read(content_length)
            if len(body) < content_length:
                return None, True, True, None
            return body, True, False, None

        return stripped, False, False, None


def _write_stdio_message(stream, payload: Dict[str, Any], framed: bool) -> None:
    raw = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    if framed:
        header = f"Content-Length: {len(raw)}\r\n\r\n".encode("ascii")
        stream.write(header + raw)
    else:
        stream.write(raw + b"\n")
    stream.flush()


def serve_stdio(stdin=None, stdout=None) -> int:
    in_stream = stdin if stdin is not None else sys.stdin.buffer
    out_stream = stdout if stdout is not None else sys.stdout.buffer

    while True:
        raw, framed, eof, read_err = _read_stdio_message(in_stream)
        if eof:
            break
        if read_err is not None:
            _write_stdio_message(out_stream, _jsonrpc_error(None, -32700, read_err), framed)
            continue
        if not raw:
            _write_stdio_message(out_stream, _jsonrpc_error(None, -32700, "Parse error."), framed)
            continue

        try:
            message = json.loads(raw.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            _write_stdio_message(
                out_stream,
                _jsonrpc_error(None, -32700, f"Parse error: {exc}"),
                framed,
            )
            continue

        response = handle_message(message)
        if response is not None:
            _write_stdio_message(out_stream, response, framed)

    return 0


def main() -> int:
    return serve_stdio()


if __name__ == "__main__":
    raise SystemExit(main())
