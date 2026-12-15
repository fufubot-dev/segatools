import asyncio
import copy
from dataclasses import replace
import json
from pathlib import Path
import struct
import sys
import tempfile
import time
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import touch_websocket as tw
import touch_receiver as tr


def source(cell=0, now=1000, native=False, down=True):
    p, downs, ups = [0] * 32, [0] * 32, [0] * 32
    p[cell] = 60 if down else 0
    downs[cell] = 1
    ups[cell] = 0 if down else 1
    flags = 3 | (tw.HARDWARE_TIME | tw.NATIVE_SOURCE if native else 0)
    return tw.Source("nativepassthrough.dll" if native else "controller.dll", flags, 1,
                     now, now if native else 0, 2, 1 << cell if down else 0,
                     tuple(p), tuple(downs), tuple(ups))


def frame(sources, role="mux", now=1000, enabled=True, instance=42):
    return tw.Frame(role, 1234, instance, 5, now, enabled, 0, sources)


class ABIAndReducerTests(unittest.TestCase):
    def test_sizes_and_roundtrip(self):
        self.assertEqual((tw.HEADER.size, tw.SOURCE.size), (64, 384))
        f = frame([source(31), source(0, native=True)])
        self.assertEqual(tw.decode_frame(tw.encode_frame(f), "mux"), f)

    def test_c_fixture(self):
        path = Path(__file__).resolve().parents[1] / "build/observer/c-fixture.bin"
        self.assertTrue(path.exists(), "run the C state test with fixture output first")
        f = tw.decode_frame(path.read_bytes(), "native")
        self.assertEqual((f.pid, f.instance, f.sequence), (1234, 42, 9))
        self.assertEqual(f.sources[0].name, "nativepassthrough.dll")
        self.assertEqual(f.sources[0].downs[31], 2)
        self.assertEqual(f.sources[0].ups[31], 2)

    def test_reject_bad_abi(self):
        data = tw.encode_frame(frame([]))
        for broken in (data[:-1], b"garbage" + data[7:], data[:8] + struct.pack("<I", 2) + data[12:],
                       data[:16] + struct.pack("<I", 17) + data[20:]):
            with self.assertRaises(ValueError): tw.decode_frame(broken, "mux")

    def test_all_cells_and_max_merge(self):
        sources = [source(i) for i in range(16)]
        f = frame(sources)
        snapshot = tw.Reducer().snapshot([f], 1001)
        self.assertEqual(snapshot["pressure"], [60] * 16 + [0] * 16)
        self.assertEqual(snapshot["pressed"], [True] * 16 + [False] * 16)
        snapshot = tw.Reducer().snapshot([frame([source(31)])], 1001)
        self.assertTrue(snapshot["pressed"][31])
        self.assertEqual(snapshot["cellOrder"], "chuniio-abi")

    def test_unknown_freshness_expiry(self):
        r = tw.Reducer(250)
        s = source(3)
        first = r.snapshot([frame([s])], 1000)
        self.assertEqual(first["sources"][0]["freshness"], "unknown")
        self.assertIsNone(first["sources"][0]["hardwareAgeMs"])
        later = r.snapshot([frame([s], now=1260)], 1260)
        self.assertFalse(any(later["pressed"]))
        self.assertTrue(later["up"][3])
        self.assertEqual(later["sources"][0]["reason"], "sample-stale")

    def test_callback_replay_is_not_native_freshness(self):
        s = replace(source(0, native=True), callback_ms=1300)
        mux = replace(s, flags=3 | tw.NATIVE_SOURCE, hardware_ms=0)
        result = tw.Reducer().snapshot([frame([mux], now=1300), frame([s], "native", 1300)], 1300)
        self.assertFalse(any(result["pressed"]))
        self.assertEqual(result["sources"][0]["reason"], "native-authoritative")
        self.assertEqual(result["sources"][1]["freshness"], "hardware")
        self.assertEqual(result["sources"][1]["hardwareAgeMs"], 300)

    def test_native_missing_fails_closed(self):
        result = tw.Reducer().snapshot([frame([replace(source(native=True), flags=3 | tw.NATIVE_SOURCE)])], 1000)
        self.assertFalse(any(result["pressed"]))
        self.assertEqual(result["sources"][0]["reason"], "native-map-missing")

    def test_multisource_disconnect_not_clearing_other_device(self):
        a, b = source(2, native=True), source(25)
        r = tw.Reducer()
        result = r.snapshot([frame([a], "native"), frame([b])], 1000)
        self.assertTrue(result["pressed"][2] and result["pressed"][25])
        a.flags = tw.NATIVE_SOURCE
        result = r.snapshot([frame([a], "native", 1001), frame([b], now=1001)], 1001)
        self.assertFalse(result["pressed"][2])
        self.assertTrue(result["pressed"][25])
        self.assertTrue(result["up"][2])

    def test_producer_stop_stale_and_clock_rollback(self):
        for f, now in ((frame([source()], enabled=False), 1001),
                       (frame([source()]), 1300), (frame([source()]), 900)):
            result = tw.Reducer().snapshot([f], now)
            self.assertFalse(any(result["pressed"]))

    def test_pulse_counters_survive_coalescing_and_counter_wrap(self):
        r, receiver = tw.Reducer(), tr.ReceiverState()
        baseline = source(5, down=False)
        baseline.downs = baseline.ups = (0,) * 32
        receiver.apply(r.snapshot([frame([baseline])], 1000))
        pulse = source(5, down=False)
        event = receiver.apply(r.snapshot([frame([pulse])], 1001))
        self.assertFalse(any(event["held"]))
        self.assertEqual(event["activity"][0]["downs"][5], 1)
        self.assertEqual(event["activity"][0]["ups"][5], 1)
        receiver.counters[("mux:0", "1234:42:1")] = ([0xffffffff] * 32, [0xffffffff] * 32)
        pulse.downs = pulse.ups = (0,) * 32
        event = receiver.apply(r.snapshot([frame([pulse])], 1002))
        self.assertEqual(event["activity"][0]["downs"], [1] * 32)

    def test_reconnect_and_epoch_reset_baseline(self):
        r, receiver = tw.Reducer(), tr.ReceiverState()
        receiver.apply(r.snapshot([frame([source()])], 1000))
        self.assertTrue(any(receiver.held))
        cleared = receiver.clear("disconnect")
        self.assertFalse(any(cleared["held"]))
        event = receiver.apply(r.snapshot([frame([source()], instance=43)], 1001))
        self.assertEqual(event["activity"], [])

    def test_receiver_rejects_old_tcp_snapshot_and_clock_rollback(self):
        snapshot = tw.Reducer().snapshot([frame([source()])], 1000)
        for now in (2000, 900):
            receiver = tr.ReceiverState()
            event = receiver.apply(snapshot, now_ms=now)
            self.assertFalse(any(receiver.held))
            self.assertEqual(event["reason"], "stale-snapshot")

    def test_disabled_config_and_validation(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "segatools.ini"
            self.assertEqual(tw.settings(path), (False, 24864, 250))
            path.write_text("[touch-websocket]\nenable=1\nport=24865\nstaleMs=100\n")
            self.assertEqual(tw.settings(path), (True, 24865, 100))
            path.write_text("[touch-websocket]\nenable=1\nport=0\n")
            with self.assertRaises(ValueError): tw.settings(path)


class SyntheticProvider:
    def __init__(self):
        self.frames = []
        self.closed = False
        self.reads = 0

    def now(self): return int(time.monotonic() * 1000)
    def read(self):
        self.reads += 1
        return copy.deepcopy(self.frames)
    def close(self): self.closed = True


async def until_snapshot(reader, predicate, limit=100):
    for _ in range(limit):
        snapshot = await asyncio.wait_for(tr.read_snapshot(reader), 1)
        if predicate(snapshot): return snapshot
    raise AssertionError("snapshot condition not reached")


class WebSocketTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.provider = SyntheticProvider()
        self.bridge = tw.Bridge(self.provider, port=0, stale_ms=50, poll_ms=2, send_timeout=.1)
        await self.bridge.start()
        self.writers = []

    async def asyncTearDown(self):
        for writer in self.writers: writer.close()
        await self.bridge.stop()

    async def connect(self):
        reader, writer = await tr.connect(self.bridge.port)
        self.writers.append(writer)
        return reader, writer

    async def test_loopback_only_no_consumer_port_busy_stop_restart(self):
        self.assertEqual(self.bridge.server.sockets[0].getsockname()[0], "127.0.0.1")
        await asyncio.sleep(.02)
        self.assertGreater(self.provider.reads, 2)  # No consumer does not stop producer reads.
        other = tw.Bridge(SyntheticProvider(), self.bridge.port)
        with self.assertRaises(OSError): await other.start()
        await other.stop()
        port = self.bridge.port
        await self.bridge.stop()
        self.assertTrue(self.provider.closed)
        self.assertFalse(self.bridge.handlers)
        self.bridge = tw.Bridge(SyntheticProvider(), port)
        await self.bridge.start()  # Listener resources released, port reusable.

    async def test_press_slide_release_disconnect_and_reconnect(self):
        reader, writer = await self.connect()
        first = await until_snapshot(reader, lambda s: not any(s["pressed"]))
        now = self.provider.now()
        self.provider.frames = [frame([source(31, now)], now=now)]
        held = await until_snapshot(reader, lambda s: s["pressed"][31])
        self.assertGreater(held["sequence"], first["sequence"])
        now = self.provider.now()
        self.provider.frames = [frame([source(8, now)], now=now)]
        slide = await until_snapshot(reader, lambda s: s["pressed"][8])
        self.assertFalse(slide["pressed"][31])
        now = self.provider.now()
        self.provider.frames = [frame([source(8, now, down=False)], now=now)]
        await until_snapshot(reader, lambda s: not any(s["pressed"]))
        writer.close()
        await writer.wait_closed()
        reader, _ = await self.connect()
        latest = await until_snapshot(reader, lambda s: not any(s["pressed"]))
        self.assertEqual(len(latest["pressure"]), 32)

    async def test_producer_silence_clears_client(self):
        now = self.provider.now()
        self.provider.frames = [frame([source(1, now, native=True)], "native", now)]
        reader, _ = await self.connect()
        await until_snapshot(reader, lambda s: s["pressed"][1])
        # Even if a map survives because the bridge owns its handle, its old
        # publication / hardware sample timestamp expires.
        cleared = await until_snapshot(reader, lambda s: not any(s["pressed"]))
        self.assertFalse(cleared["producers"][0]["live"])

    async def test_real_disconnect_zero_before_stale_timeout(self):
        now = self.provider.now()
        self.provider.frames = [frame([source(1, now, native=True)], "native", now)]
        reader, _ = await self.connect()
        await until_snapshot(reader, lambda s: s["pressed"][1])
        s = replace(source(1, self.provider.now(), native=True), flags=tw.NATIVE_SOURCE)
        self.provider.frames = [frame([s], "native", self.provider.now())]
        cleared = await until_snapshot(reader, lambda s: not any(s["pressed"]))
        self.assertEqual(cleared["sources"][0]["reason"], "source-invalid")

    async def test_capacity_one_discards_old_keeps_pulse_counts(self):
        # Force an actual TCP client's application send queue to stay occupied
        # in this test, then verify the same capacity-one broadcast path.
        reader, _ = await self.connect()
        await tr.read_snapshot(reader)
        await asyncio.sleep(.01)
        queue, _ = next(iter(self.bridge.clients.values()))
        await self.bridge.stop()  # Cancel live senders before controlled queue test.
        dummy = object()
        self.bridge.clients[dummy] = queue, None
        self.bridge.broadcast(b"old-held")
        self.bridge.broadcast(b"neutral-with-down-and-up-counts")
        self.assertEqual(queue.qsize(), 1)
        self.assertEqual(queue.get_nowait(), b"neutral-with-down-and-up-counts")
        self.assertGreater(self.bridge.replaced, 0)
        self.bridge.clients.clear()

    async def test_slow_tcp_client_does_not_block_other_client(self):
        slow_reader, slow_writer = await self.connect()
        await tr.read_snapshot(slow_reader)
        slow_writer.transport.pause_reading()
        reader, _ = await self.connect()
        # Large bounded 16-source snapshots quickly fill the paused socket.
        start = time.monotonic()
        while time.monotonic() - start < 1:
            now = self.provider.now()
            sources = [source(i, now) for i in range(16)]
            for s in sources: s.downs = s.ups = (0xffffffff,) * 32
            self.provider.frames = [frame(sources, now=now)]
            await until_snapshot(reader, lambda s: bool(s["sources"]))
        self.assertGreater(self.provider.reads, 30)
        self.assertGreater(self.bridge.replaced, 0)
        self.assertLessEqual(len(self.bridge.clients), 1)  # Stalled TCP writer timed out.

    async def test_stop_closes_incomplete_handshake_and_clients(self):
        raw_reader, raw_writer = await asyncio.open_connection("127.0.0.1", self.bridge.port)
        self.writers.append(raw_writer)
        raw_writer.write(b"GET /touch HTTP/1.1\r\n")
        await raw_writer.drain()
        reader, _ = await self.connect()
        await tr.read_snapshot(reader)
        await self.bridge.stop()
        self.assertEqual(await asyncio.wait_for(raw_reader.read(), 1), b"")
        self.assertFalse(self.bridge.handlers)

    async def test_remote_origin_rejected_and_application_message_readonly(self):
        reader, writer = await asyncio.open_connection("127.0.0.1", self.bridge.port)
        self.writers.append(writer)
        writer.write(b"GET /touch HTTP/1.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                     b"Host: 127.0.0.1\r\n"
                     b"Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n"
                     b"Origin: https://example.com\r\n\r\n")
        await writer.drain()
        self.assertTrue((await reader.read()).startswith(b"HTTP/1.1 400"))
        reader, writer = await self.connect()
        await tr.read_snapshot(reader)
        writer.write(b"\x81\x80\x00\x00\x00\x00")  # masked, zero-size text: disallowed
        await writer.drain()
        data = await asyncio.wait_for(reader.read(), 1)
        self.assertIn(b"\x88\x02\x03\xf0", data)  # close 1008


if __name__ == "__main__": unittest.main(verbosity=2)
