#!/usr/bin/env python3
"""Optional read-only loopback bridge. Python 3.10+, standard library only."""
from __future__ import annotations

import argparse
import asyncio
import base64
import configparser
import ctypes
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import struct
import sys
import time
from urllib.parse import urlsplit

HEADER = struct.Struct("<8sIIIIQQQIIII")
SOURCE = struct.Struct("<64sIIQQII32s32I32I")
FRAME_SIZE = 6208
CONNECTED, VALID, HARDWARE_TIME, EXPIRED, NATIVE_SOURCE = 1, 2, 4, 8, 16
WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


@dataclass
class Source:
    name: str
    flags: int = 0
    generation: int = 0
    callback_ms: int = 0
    hardware_ms: int = 0
    sequence: int = 0
    pressed: int = 0
    pressure: tuple[int, ...] = (0,) * 32
    downs: tuple[int, ...] = (0,) * 32
    ups: tuple[int, ...] = (0,) * 32


@dataclass
class Frame:
    role: str
    pid: int
    instance: int
    sequence: int
    published_ms: int
    enabled: bool
    dropped: int
    sources: list[Source]


def decode_frame(data: bytes, role: str) -> Frame:
    if len(data) != FRAME_SIZE:
        raise ValueError("wrong mapping size")
    h = HEADER.unpack_from(data)
    if h[0] != b"CHUTCH1\0" or h[1] != 1 or h[2] != FRAME_SIZE or h[3] > 16:
        raise ValueError("unsupported mapping schema")
    sources = []
    for i in range(h[3]):
        s = SOURCE.unpack_from(data, HEADER.size + i * SOURCE.size)
        sources.append(Source(s[0].split(b"\0", 1)[0].decode("utf-8", "replace"),
                              *s[1:7], tuple(s[7]), tuple(s[8:40]), tuple(s[40:72])))
    return Frame(role, h[4], h[5], h[6], h[7], bool(h[8]), h[9], sources)


def encode_frame(frame: Frame) -> bytes:
    """Portable ABI fixture encoder for synthetic tests, not a device writer."""
    data = bytearray(FRAME_SIZE)
    HEADER.pack_into(data, 0, b"CHUTCH1\0", 1, FRAME_SIZE, len(frame.sources),
                     frame.pid, frame.instance, frame.sequence, frame.published_ms,
                     int(frame.enabled), frame.dropped, 0, 0)
    for i, s in enumerate(frame.sources):
        SOURCE.pack_into(data, HEADER.size + i * SOURCE.size,
                         s.name.encode("utf-8")[:63], s.flags, s.generation,
                         s.callback_ms, s.hardware_ms, s.sequence, s.pressed,
                         bytes(s.pressure), *s.downs, *s.ups)
    return bytes(data)


def bits(mask: int) -> list[bool]:
    return [bool(mask & (1 << i)) for i in range(32)]


def age(now: int, stamp: int) -> int | None:
    return now - stamp if stamp and now >= stamp else None


class Reducer:
    def __init__(self, stale_ms: int = 250):
        self.stale_ms = stale_ms
        self.sequence = 0
        self.previous_mask = 0

    def snapshot(self, frames: list[Frame], now: int) -> dict:
        # A native map is authoritative even while invalid/stale/stopped. This
        # prevents the mux's cached native callbacks from reviving a held cell.
        native_present = any(f.role == "native" for f in frames)
        pressure, mask, sources, producers = [0] * 32, 0, [], []
        for frame in frames:
            pub_age = age(now, frame.published_ms)
            live = frame.enabled and pub_age is not None and pub_age <= self.stale_ms
            producers.append(dict(role=frame.role, pid=frame.pid, epoch=frame.instance,
                                  sequence=frame.sequence, enabled=frame.enabled,
                                  live=live, ageMs=pub_age, dropped=frame.dropped))
            for index, s in enumerate(frame.sources):
                is_native = bool(s.flags & NATIVE_SOURCE) or s.name.lower() == "nativepassthrough.dll"
                shadowed = frame.role == "mux" and is_native
                # Marker with no native map is also fail-closed, since its
                # callbacks cannot provide real hardware freshness.
                hw_age = age(now, s.hardware_ms) if s.flags & HARDWARE_TIME else None
                cb_age = age(now, s.callback_ms)
                sample_age = hw_age if s.flags & HARDWARE_TIME else cb_age
                valid = (live and not shadowed and (s.flags & (CONNECTED | VALID)) == 3
                         and sample_age is not None and sample_age <= self.stale_ms)
                reason = ("native-authoritative" if shadowed and native_present else
                          "native-map-missing" if shadowed else
                          "producer-stopped" if not frame.enabled else
                          "producer-stale" if not live else
                          "source-invalid" if (s.flags & 3) != 3 else
                          "sample-stale" if not valid else "ok")
                effective = s.pressed if valid else 0
                effective_pressure = list(s.pressure) if valid else [0] * 32
                mask |= effective
                pressure = [max(a, b) for a, b in zip(pressure, effective_pressure)]
                sources.append(dict(id=f"{frame.role}:{index}", name=s.name,
                                    epoch=f"{frame.pid}:{frame.instance}:{s.generation}",
                                    sequence=s.sequence, connected=bool(s.flags & CONNECTED),
                                    valid=bool(valid), reason=reason,
                                    freshness="hardware" if s.flags & HARDWARE_TIME else "unknown",
                                    hardwareAgeMs=hw_age, callbackAgeMs=cb_age,
                                    expired=bool(s.flags & EXPIRED),
                                    pressure=effective_pressure, pressed=bits(effective),
                                    downCount=list(s.downs), upCount=list(s.ups)))
        self.sequence += 1
        down = bits(mask & ~self.previous_mask)
        up = bits(self.previous_mask & ~mask)
        self.previous_mask = mask
        return dict(schema="segatools.touch.v1", sequence=self.sequence,
                    clock="windows-uptime-ms", timestampMs=now, cellOrder="chuniio-abi",
                    pressure=pressure, pressed=bits(mask), down=down, up=up,
                    sources=sources, producers=producers)


class WindowsProvider:
    """Open only the observer mappings, never COM/HID or the game input pipe."""
    def __init__(self, pid: int):
        if os.name != "nt":
            raise RuntimeError("live mapping reader requires Windows; tests use synthetic frames")
        from ctypes import wintypes as w
        self.api = ctypes.WinDLL("kernel32", use_last_error=True)
        for name, args, result in [
            ("OpenFileMappingW", [w.DWORD, w.BOOL, w.LPCWSTR], w.HANDLE),
            ("OpenMutexW", [w.DWORD, w.BOOL, w.LPCWSTR], w.HANDLE),
            ("MapViewOfFile", [w.HANDLE, w.DWORD, w.DWORD, w.DWORD, ctypes.c_size_t], ctypes.c_void_p),
            ("UnmapViewOfFile", [ctypes.c_void_p], w.BOOL),
            ("CloseHandle", [w.HANDLE], w.BOOL),
            ("WaitForSingleObject", [w.HANDLE, w.DWORD], w.DWORD),
            ("ReleaseMutex", [w.HANDLE], w.BOOL),
            ("GetTickCount64", [], ctypes.c_uint64),
        ]:
            fn = getattr(self.api, name)
            fn.argtypes, fn.restype = args, result
        self.pid, self.handles = pid, {}

    def now(self) -> int:
        return self.api.GetTickCount64()

    def read(self) -> list[Frame]:
        result = []
        for role in ("mux", "native"):
            if role not in self.handles:
                name = f"Local\\SegatoolsTouch.v1.{self.pid}.{role}"
                mapping = self.api.OpenFileMappingW(4, False, name)  # FILE_MAP_READ
                mutex = self.api.OpenMutexW(0x100001, False, name + ".lock")
                view = self.api.MapViewOfFile(mapping, 4, 0, 0, FRAME_SIZE) if mapping else None
                if not (mapping and mutex and view):
                    if view: self.api.UnmapViewOfFile(view)
                    if mapping: self.api.CloseHandle(mapping)
                    if mutex: self.api.CloseHandle(mutex)
                    continue
                self.handles[role] = mapping, mutex, view
            _, mutex, view = self.handles[role]
            if self.api.WaitForSingleObject(mutex, 0) not in (0, 0x80):
                # Keep last read frame when a reader briefly owns the mutex;
                # its publication/sample age still expires normally.
                continue
            try:
                data = ctypes.string_at(view, FRAME_SIZE)
            finally:
                self.api.ReleaseMutex(mutex)
            try:
                result.append(decode_frame(data, role))
            except ValueError:
                pass  # Producer may not have published its first frame yet.
        return result

    def close(self):
        for mapping, mutex, view in self.handles.values():
            self.api.UnmapViewOfFile(view)
            self.api.CloseHandle(mapping)
            self.api.CloseHandle(mutex)
        self.handles.clear()


def ws_frame(payload: bytes, opcode: int = 1) -> bytes:
    if len(payload) < 126:
        return bytes([0x80 | opcode, len(payload)]) + payload
    if len(payload) <= 65535:
        return bytes([0x80 | opcode, 126]) + struct.pack("!H", len(payload)) + payload
    return bytes([0x80 | opcode, 127]) + struct.pack("!Q", len(payload)) + payload


class Bridge:
    def __init__(self, provider, port: int = 24864, stale_ms: int = 250,
                 poll_ms: int = 8, send_timeout: float = .5):
        self.provider, self.port = provider, port
        self.reducer = Reducer(stale_ms)
        self.poll_ms, self.send_timeout = poll_ms, send_timeout
        self.server = self.pump = None
        self.clients: dict[asyncio.Task, tuple[asyncio.Queue, asyncio.StreamWriter]] = {}
        self.handlers: set[asyncio.Task] = set()
        self.last_frames = {}
        self.latest = ws_frame(json.dumps(self.reducer.snapshot([], provider.now())).encode())
        self.closed = False
        self.replaced = 0

    async def start(self):
        # There is deliberately no host/listen-address option.
        self.server = await asyncio.start_server(self.handle, "127.0.0.1", self.port,
                                                limit=8192)
        self.port = self.server.sockets[0].getsockname()[1]
        self.pump = asyncio.create_task(self.publish())

    def broadcast(self, message: bytes):
        self.latest = message
        for queue, _ in list(self.clients.values()):
            if queue.full():
                queue.get_nowait()
                self.replaced += 1
            queue.put_nowait(message)

    async def publish(self):
        try:
            while True:
                for frame in self.provider.read():
                    self.last_frames[frame.role] = frame
                snapshot = self.reducer.snapshot(list(self.last_frames.values()), self.provider.now())
                self.broadcast(ws_frame(json.dumps(snapshot, separators=(",", ":")).encode()))
                await asyncio.sleep(self.poll_ms / 1000)
        except asyncio.CancelledError:
            pass

    async def stop(self):
        if self.closed: return
        self.closed = True
        if self.pump:
            self.pump.cancel()
            await self.pump
        self.broadcast(ws_frame(json.dumps(self.reducer.snapshot([], self.provider.now())).encode()))
        await asyncio.sleep(0)  # Give active senders the neutral snapshot.
        if self.server:
            self.server.close()
        tasks = list(self.handlers)
        for task, (_, writer) in list(self.clients.items()):
            writer.close()
            task.cancel()
        for task in tasks:
            task.cancel()
        if tasks: await asyncio.gather(*tasks, return_exceptions=True)
        if self.server:
            await self.server.wait_closed()
        self.provider.close()

    async def handle(self, reader, writer):
        task = asyncio.current_task()
        self.handlers.add(task)
        send = receive = None
        try:
            if self.closed or len(self.handlers) > 16:
                writer.write(b"HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
                return
            data = await asyncio.wait_for(reader.readuntil(b"\r\n\r\n"), 3)
            if len(data) > 8192: raise ValueError("headers too large")
            lines = data.decode("ascii").split("\r\n")
            if lines[0] != "GET /touch HTTP/1.1": raise ValueError("path")
            headers = {}
            for line in lines[1:]:
                if not line: continue
                name, value = line.split(":", 1)
                name = name.lower()
                if name in headers: raise ValueError("duplicate header")
                headers[name] = value.strip()
            key = headers.get("sec-websocket-key", "")
            if (headers.get("upgrade", "").lower() != "websocket"
                    or not headers.get("host")
                    or "upgrade" not in [v.strip().lower() for v in headers.get("connection", "").split(",")]
                    or headers.get("sec-websocket-version") != "13"
                    or len(base64.b64decode(key, validate=True)) != 16):
                raise ValueError("upgrade")
            origin = headers.get("origin")
            if origin and origin != "null":
                url = urlsplit(origin)
                if url.scheme not in ("http", "https") or url.hostname not in ("127.0.0.1", "localhost", "::1"):
                    raise ValueError("non-local origin")
            accept = base64.b64encode(hashlib.sha1((key + WS_GUID).encode()).digest()).decode()
            writer.write(("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                          f"Connection: Upgrade\r\nSec-WebSocket-Accept: {accept}\r\n\r\n").encode())
            await asyncio.wait_for(writer.drain(), self.send_timeout)
            writer.transport.set_write_buffer_limits(high=16384, low=8192)
            queue = asyncio.Queue(maxsize=1)
            queue.put_nowait(self.latest)
            self.clients[task] = queue, writer
            send = asyncio.create_task(self.send_loop(queue, writer))
            receive = asyncio.create_task(self.read_controls(reader, writer))
            await asyncio.wait((send, receive), return_when=asyncio.FIRST_COMPLETED)
        except (ValueError, UnicodeError, asyncio.LimitOverrunError):
            writer.write(b"HTTP/1.1 400 Bad Request\r\nContent-Length: 0\r\nConnection: close\r\n\r\n")
        except (asyncio.IncompleteReadError, ConnectionError, OSError, asyncio.TimeoutError, asyncio.CancelledError):
            pass
        finally:
            self.handlers.discard(task)
            self.clients.pop(task, None)
            for child in (send, receive):
                if child: child.cancel()
            await asyncio.gather(*(c for c in (send, receive) if c), return_exceptions=True)
            writer.close()
            try: await asyncio.wait_for(writer.wait_closed(), .5)
            except (OSError, asyncio.TimeoutError): pass

    async def send_loop(self, queue, writer):
        while True:
            writer.write(await queue.get())
            await asyncio.wait_for(writer.drain(), self.send_timeout)

    async def read_controls(self, reader, writer):
        while True:
            a, b = await reader.readexactly(2)
            opcode, length = a & 15, b & 127
            if a & 0xf0 != 0x80 or not b & 0x80 or opcode not in (8, 9, 10) or length > 125:
                writer.write(ws_frame(struct.pack("!H", 1008), 8))
                return  # Read-only protocol: client application messages rejected.
            mask = await reader.readexactly(4)
            encoded = await reader.readexactly(length)
            payload = bytes(x ^ mask[i % 4] for i, x in enumerate(encoded))
            if opcode == 8:
                writer.write(ws_frame(payload, 8))
                return
            if opcode == 9:
                writer.write(ws_frame(payload, 10))
                await asyncio.wait_for(writer.drain(), self.send_timeout)


def settings(path: Path) -> tuple[bool, int, int]:
    config = configparser.ConfigParser(interpolation=None)
    config.read(path, encoding="utf-8-sig")
    section = config["touch-websocket"] if config.has_section("touch-websocket") else {}
    enabled = str(section.get("enable", "0")).strip() == "1"
    port = int(section.get("port", "24864"))
    stale = int(section.get("staleMs", "250"))
    if not 1024 <= port <= 65535 or not 50 <= stale <= 10000:
        raise ValueError("port must be 1024..65535, staleMs 50..10000")
    return enabled, port, stale


async def run(config_path: Path, pid: int):
    enabled, port, stale = settings(config_path)
    if not enabled:
        print("touch-websocket is disabled; no listener opened")
        return
    provider = WindowsProvider(pid)
    bridge = Bridge(provider, port, stale)
    try:
        await bridge.start()
        print(f"Read-only touch stream: ws://127.0.0.1:{bridge.port}/touch (PID {pid})", flush=True)
        # INI disable closes the listener, clients and mapping reader. Re-enable
        # is deliberately manual; no service, startup hook or daemon is added.
        while settings(config_path)[0]:
            await asyncio.sleep(.5)
    finally:
        await bridge.stop()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", type=Path, required=True)
    parser.add_argument("--pid", type=int, required=True, help="PID of the game process exporting the observer map")
    args = parser.parse_args()
    if args.pid <= 0: parser.error("PID must be positive")
    try:
        asyncio.run(run(args.config.resolve(), args.pid))
    except KeyboardInterrupt:
        pass
    except (OSError, RuntimeError, ValueError, configparser.Error) as error:
        print(f"touch-websocket: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
