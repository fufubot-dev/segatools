# Optional local touch WebSocket

This development feature exposes touch input to a local consumer such as a
Bongo Cat adapter. It is **disabled by default**. It does not emit keyboard or
gamepad input and does not control LEDs. The specific Bongo Cat version and its
input API must still be identified before writing that adapter.

## Capture coverage

| Game input path | Observer coverage | Hardware freshness |
| --- | --- | --- |
| `chuniio-mux.dll` and its loaded touch DLLs | Per-module 32-cell slider callback, before the existing max merge | Unknown unless separately observed by the native producer |
| `nativepassthrough.dll` serial slider bridge, either direct as an IO DLL or loaded by mux | Valid decoded `SLIDER_CMD_AUTO_SCAN` packets, plus connect/disconnect state | Timestamp of receipt of a valid 32-cell hardware packet |
| Native game COM mode, e.g. `[io4] enable=0`, `[slider] enable=0`, bypassing the DLL bridge | **Not captured** | No observer data |
| A single third-party IO DLL loaded without mux | **Not captured** by this patch | No observer data |

The native producer is authoritative for native serial touch. A mux source
carrying the optional `chuni_io_touch_observer_native` marker (also the standard
`nativepassthrough.dll` name) is ignored by the consumer merge. This remains true
when the native map is absent or stale, to avoid reviving old serial state from
repeated callbacks. Use the updated mux and native DLL together.

Tasoller / Plus, YubiDeck and other leaf DLLs remain compatible with the existing
mux input API. Their observer data has `freshness: "unknown"`: a callback proves
that the DLL invoked the callback, **not** that the controller provided a fresh
sample. If a leaf continues replaying cached touch after a device disconnect,
this patch cannot distinguish that from a sustained real touch. A future leaf
metadata API needs hardware sample sequence/time, connection state and epoch.

No AIR fields are exported in v1. Cells retain the `chuniio` callback ABI order;
there is no inferred hand identity, left/right swap, coordinate interpolation
or LED-to-touch conversion. Left/right regions require controller calibration.

## Enable manually on Windows

Build the modified mux/native DLLs for the game architecture. Deployment and
starting the real game are separate actions; this patch performs neither.
In the game's INI:

```ini
[touch-websocket]
enable=1
port=24864
staleMs=250
pressThreshold=20
releaseThreshold=10
```

The config UI exposes these fields in advanced mode, in every supported locale.
The C publisher reads config on `chuni_io_slider_start`; restart the game to
apply changes. `chuni_io_slider_stop` stops the observer worker and releases its
mapping, mutex and event handles, without stopping the existing native COM
owner. The default `enable=0` creates no observer thread or mapping.

With Python 3.10 or newer already available on the same Windows PC, manually run:

```powershell
python tools/touch_websocket.py --config C:\path\to\segatools.ini --pid 1234
python tools/touch_receiver.py --port 24864
```

Replace `1234` with the game PID. No third-party Python packages are needed.
The endpoint is **`ws://127.0.0.1:24864/touch`**. There is no host option, remote
listener, firewall rule, service installation, startup task or credential.
The provider can run as either 32-bit or 64-bit Python and read either game
architecture, because the 6208-byte mapping contains fixed-width fields and no
pointers. Runtime Windows validation remains required.

If config is disabled, the bridge exits before opening a listener. Editing
`enable=0` while the bridge is running closes the bridge and its mapping handles
within approximately 500 ms. Restart the game to apply that setting to the C
publisher as well. Ctrl+C also closes the bridge. Re-enabling is manual.
Port occupation or a missing publisher makes no changes to the game: a bind
failure exits the bridge; a missing publisher produces a neutral touch stream.

## JSON protocol: `segatools.touch.v1`

Each text message is a full snapshot. The endpoint accepts WebSocket ping/pong
and close frames; client application messages are rejected with close code
1008. The handshake and frame layout follow [RFC 6455](https://www.rfc-editor.org/rfc/rfc6455),
without extensions, compression, TLS or binary application messages. A browser
Origin must be local (`localhost`, `127.0.0.1` or `::1`); absent/`null` origins
allow native receivers and local files.

| Field | Meaning |
| --- | --- |
| `schema` | Literal `segatools.touch.v1` |
| `sequence` | Bridge sequence, increasing during this connection's server session |
| `timestampMs`, `clock` | Windows uptime milliseconds, `windows-uptime-ms`; not wall-clock time |
| `cellOrder` | Literal `chuniio-abi`; indices 0..31 match the DLL callback unchanged |
| `pressure` | All 32 effective pressure bytes; invalid/stale sources contribute zero |
| `pressed` | All 32 effective held booleans |
| `down`, `up` | Aggregate edges between bridge samples; may be coalesced for a slow client |
| `sources[]` | Per-source validity, freshness, pressure, held state and cumulative edge counters |
| `producers[]` | Map role, PID, epoch, publication sequence, live state, publication age and dropped callback count |

A source includes `id`, `name`, `epoch`, `sequence`, `connected`, `valid`,
`reason`, `freshness`, `hardwareAgeMs`, `callbackAgeMs`, `expired`, and four
32-element arrays: `pressure`, `pressed`, `downCount`, `upCount`.
`epoch` includes PID, publisher instance and connection generation. Counter
deltas are unsigned 32-bit modular differences **within the same source epoch**.
Unknown hardware age is `null`. Do not interpret callback age as hardware age.
Sources ignored by the native-authority rule have `valid=false` and an explicit
reason; do not animate both native and its shadowed mux source.

The default press rule is pressure >= 20. An already-held cell is released at
pressure <= 10. Pressure remains available independently of these thresholds.
Multiple sources merge using maximum effective pressure and OR of held cells.
Disconnecting one source does not clear another source's held cells.

## Consumer rules

1. Replace the entire held state with each `pressed` array. Never infer a
   persistent hold solely from `down` events or counter increments.
2. Use per-source `downCount`/`upCount` deltas for short pulse animations. A
   down/up pair can be retained even when the latest held state is already zero.
   Reset counter baselines on source epoch changes and reconnect; do not replay
   old history on initial connection. Ignore shadowed/invalid source activity.
3. Clear all held state on WebSocket close/error and on a receiver deadline
   (the reference receiver uses 750 ms). On local Windows it also compares the
   snapshot's uptime timestamp to reject queued TCP snapshots older than the
   deadline. Old state must not survive a dead bridge.
4. Treat `freshness="unknown"` as a real limitation, especially with cached leaf
   callbacks. Hardware freshness is guaranteed only for decoded native packets.

`tools/touch_receiver.py` implements full-state assignment, modular counters,
reconnect baselines and close/timeout clear. It only prints JSON; it is not a
Bongo Cat plugin and never injects system input. A Bongo adapter can consume this
protocol directly if that version has a custom input API. A virtual gamepad or
keyboard adapter should only be considered after verifying its supported API.

## Failure and backpressure behavior

- The game hot callback uses `TryEnterCriticalSection` and fixed-size state
  copies. It performs no network calls, device reads, allocations, or waits for
  a receiver. The existing game input merge and LED path remain unchanged.
- An optional worker copies the snapshot every 8 ms. It acquires the shared
  observer mutex with timeout zero, never waiting for the bridge's reader.
- A contended local observer lock drops that observer update, increments the
  dropped count and requests a release of the affected observer source. This
  favors avoiding a stuck overlay; it is **not a lossless event recorder**.
- The bridge reads only observer mappings, with a zero-timeout mutex and
  `FILE_MAP_READ`. It never opens COM/HID/WinUSB and does not compete for device
  ownership. Native hardware timestamps advance only at actual valid packets;
  the existing 16 ms cached game callbacks do not update those timestamps.
- Both the C worker and bridge expire data. A dead producer's map may remain
  alive because the bridge owns a reader handle; publication age still clears
  the input. Clock rollback also fails closed.
- Each client has a capacity-one pending snapshot queue. Old pending snapshots
  are replaced. Cumulative captured edge counts survive this replacement.
  A blocked TCP drain times out after 500 ms and disconnects that client.
  TCP bytes already sent cannot be retracted; receiver close/deadline rules are
  still required. No consumer, a missing map or a slow client cannot block the
  game input thread.
- Enabling/disabling the observer never starts a second serial reader. Missing
  hardware follows the existing bridge's retry behavior and yields neutral data.

## Development validation

Portable synthetic tests, using no controller or game:

```sh
mkdir -p build/observer
cc -std=c11 -Wall -Wextra -Werror -I. tests/touch_observer_state_test.c \
  util/touch-observer-state.c -o build/observer/state-test
build/observer/state-test build/observer/c-fixture.bin
python3 -m unittest discover -s tests -p 'test_touch_websocket.py' -v
```

The C test verifies all 32 cells, threshold hysteresis, coalesced pulses,
hardware freshness vs callback replay, expiry, disconnect, generation and clock
rollback. Python tests read the real C-generated ABI fixture, then exercise the
reducer and live loopback sockets: start/stop/rebind, no consumer, busy port,
reconnect, press/slide/release, dead producer, real disconnect, multiple sources,
coalescing, slow TCP receiver, incomplete handshake and read-only/Origin rules.

The modified DLL targets build via the existing Meson cross files:

```sh
meson setup --cross-file cross-mingw-32.txt --wrap-mode=nodownload build/observer32
ninja -C build/observer32 chuniio/chuniio-mux.dll chuniio/nativepassthrough.dll
meson setup --cross-file cross-mingw-64.txt --wrap-mode=nodownload build/observer64
ninja -C build/observer64 chuniio/chuniio-mux.dll chuniio/nativepassthrough.dll
```

These are development outputs, not an official release package. Cross-linking
does not validate Windows mapping lifecycle, game timing or real hardware. The
standalone `tests/touch_observer_windows_test.c` smoke test can be compiled with
either MinGW compiler using `util/touch-observer-state.c` and
`util/touch-observer-win.c` (set `-D_WIN32_WINNT=0x0601 -I.`). It verifies startup
without a consumer, read-only mapping ABI, a stalled reader, sample expiry,
stop/restart epoch changes and disabled-config resource cleanup without devices.
It has been cross-compiled on macOS, **not run on Windows**. The next validation
should run that synthetic Windows mapping smoke test, then the
actual IO mode/controllers and finally the identified Bongo consumer under
separate authorization.
