#!/usr/bin/env python3
"""Read-only reference receiver. Prints state; does not inject keys or device IO."""
from __future__ import annotations

import argparse
import asyncio
import base64
import ctypes
import hashlib
import json
import os
import struct
import sys

from touch_websocket import WS_GUID

if os.name == "nt":
    _get_tick = ctypes.WinDLL("kernel32").GetTickCount64
    _get_tick.argtypes, _get_tick.restype = [], ctypes.c_uint64
else:
    _get_tick = None


async def connect(port: int):
    reader, writer = await asyncio.open_connection("127.0.0.1", port, limit=8192)
    key = base64.b64encode(os.urandom(16)).decode()
    writer.write((f"GET /touch HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\n"
                  "Upgrade: websocket\r\nConnection: Upgrade\r\n"
                  f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n").encode())
    try:
        await asyncio.wait_for(writer.drain(), 1)
        headers = await asyncio.wait_for(reader.readuntil(b"\r\n\r\n"), 2)
        expected = base64.b64encode(hashlib.sha1((key + WS_GUID).encode()).digest())
        if not headers.startswith(b"HTTP/1.1 101 ") or b"Sec-WebSocket-Accept: " + expected not in headers:
            raise ValueError("WebSocket handshake rejected")
    except BaseException:
        writer.close()
        await writer.wait_closed()
        raise
    return reader, writer


async def read_snapshot(reader):
    a, b = await reader.readexactly(2)
    if a != 0x81 or b & 0x80:
        raise ValueError("expected an unmasked final JSON text frame")
    size = b & 127
    if size == 126: size = struct.unpack("!H", await reader.readexactly(2))[0]
    if size == 127: size = struct.unpack("!Q", await reader.readexactly(8))[0]
    if size > 131072: raise ValueError("snapshot too large")
    result = json.loads(await reader.readexactly(size))
    if (result.get("schema") != "segatools.touch.v1" or len(result.get("pressed", [])) != 32
            or len(result.get("pressure", [])) != 32):
        raise ValueError("snapshot schema")
    return result


class ReceiverState:
    def __init__(self):
        self.held = [False] * 32
        self.counters = {}
        self.sequence = 0

    def clear(self, reason: str) -> dict:
        self.held = [False] * 32
        self.counters.clear()
        self.sequence = 0
        return dict(event="clear", reason=reason, held=self.held.copy())

    def apply(self, snapshot: dict, now_ms: int | None = None, max_age_ms: int = 750) -> dict:
        # Local Windows peers share the uptime clock. Do not animate queued
        # snapshots that are already old when they arrive from the TCP buffer.
        stamp = snapshot["timestampMs"]
        if now_ms is not None and (now_ms < stamp or now_ms - stamp > max_age_ms):
            return self.clear("stale-snapshot")
        # Always assign the authoritative full held state. Counters indicate
        # activity/pulses only; they must never be used to leave a cell held.
        self.held = list(snapshot["pressed"])
        self.sequence = snapshot["sequence"]
        deltas = []
        next_counters = {}
        for source in snapshot["sources"]:
            key = source["id"], source["epoch"]
            down, up = source["downCount"], source["upCount"]
            old = self.counters.get(key)
            if old is not None:
                # uint32 counters wrap; source epoch changes reset the baseline.
                deltas.append(dict(id=source["id"], valid=source["valid"],
                                   downs=[(a - b) & 0xffffffff for a, b in zip(down, old[0])],
                                   ups=[(a - b) & 0xffffffff for a, b in zip(up, old[1])]))
            next_counters[key] = down, up
        self.counters = next_counters
        return dict(event="snapshot", sequence=self.sequence, held=self.held.copy(), activity=deltas)


async def receive(port: int, once: bool, timeout_ms: int):
    state = ReceiverState()
    while True:
        writer = None
        try:
            reader, writer = await connect(port)
            state.clear("connected")  # Reconnect starts a new counter baseline.
            while True:
                snapshot = await asyncio.wait_for(read_snapshot(reader), timeout_ms / 1000)
                previous = state.held.copy()
                event = state.apply(snapshot, _get_tick() if _get_tick else None, timeout_ms)
                if event["event"] == "clear":
                    print(json.dumps(event), flush=True)
                    continue
                if state.held != previous or any(any(x["downs"]) or any(x["ups"]) for x in event["activity"]):
                    print(json.dumps(event, separators=(",", ":")), flush=True)
        except (OSError, ValueError, asyncio.IncompleteReadError, asyncio.TimeoutError) as error:
            print(json.dumps(state.clear(type(error).__name__)), flush=True)
        finally:
            if writer:
                writer.close()
                try: await asyncio.wait_for(writer.wait_closed(), .5)
                except (OSError, asyncio.TimeoutError): pass
        if once: return
        await asyncio.sleep(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=24864)
    parser.add_argument("--once", action="store_true", help="exit on disconnect instead of retrying")
    parser.add_argument("--timeout-ms", type=int, default=750)
    args = parser.parse_args()
    if not 1 <= args.port <= 65535 or not 100 <= args.timeout_ms <= 10000:
        parser.error("invalid port or receiver timeout")
    try:
        asyncio.run(receive(args.port, args.once, args.timeout_ms))
    except KeyboardInterrupt:
        print(json.dumps(ReceiverState().clear("stopped")), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
