# Segatools (fufubot fork)

English | [简体中文](README.zh-CN.md)

Loaders, hooks, and hardware I/O emulators for SEGA Nu / ALLS platform titles.

> This fork originally started with a simple goal: maintaining a practical, plug-and-play workflow for CHUNITHM controllers across mainstream hardware (**Yubideck**, **TASOLLER**, **TASOLLER Plus**, **GaoSan / 高三**), keeping real devices on hand long-term to preserve compatibility.
>
> After long consideration, we decided to open-source this repository here under `fufubot-dev`. There has been too much unnecessary community drama around closed-source builds, and in the AI era, insisting on keeping core hooks and I/O tools closed-source makes no sense anyway. Certain controller IO DLLs are not included here because they are modified from vendor-provided private source code that cannot be redistributed without authorization (see [Scope & Support Policy](#scope--support-policy) below). Ongoing open-source updates will be synced here regularly.

> **Upstream Lineage & Acknowledgements**
>
> This repository is built on top of the original **Segatools** created by **Tau** (git history preserved directly from Tau's upstream commit `26cf9aa`), and incorporates / builds upon work from many community contributors across the segatools ecosystem:
>
> - **Original Segatools Upstream (through `26cf9aa`)**: **Tau** (original author), **icex2**, **Matt Bilker**, **Shiz**, **dogtopus**, **Bemani Witch**, **Karl**, **Will Toohey**, **Felix**, **James Liu**, **Sam Sun**, **seika1**.
> - **Community Forks & Contributors**: **Fang Lu (`ilufang`)**, **samnyan**, **Sucareto / Sucaretto**, **Felix**, **MoeGrid**, **Bemani Witch**, **icex2**, **Treeskin**, **Spade Lushen**, **PollyBEAR**, **Raki Saionji**, **mahuyo**, **nerimoe**, **Kevin Trocolli (`Hay1tsme`)**, **kyoubate-haruka**, **Bottersnike**, **Kagamine Haku**, **zaphkito**.
> - **Ported / Adapted Modules**: **TeamTofuShop / dniel97** (`unityhook` Doorstop integration, `chuniio` LED pipe/serial output architecture, and modern `gfxhook`/`mu3hook`/`cmhook` compatibility).
> - **This Fork**: **huajip** (Chusan 32/64-bit integration, ImGui overlay, `chuniio-mux`/`aimeio-mux`/`aime2x`, Brokenithm Web & 120Hz OBS overlay suite, `nativepassthrough`, modular `web/chusan-config`, VFS/COM/DST hardening).
>
> **Note on Git History**
>
> Upstream git history is preserved directly through Tau's commit `26cf9aa`. Subsequent work was developed in a private repository alongside third-party vendor-authorized proprietary controller drivers, private distribution packaging, and internal tooling that cannot be redistributed publicly. To prevent leaking third-party proprietary code, private infrastructure details, or internal build artifacts through raw commit history, the open-source modules are exported here as a clean baseline commit on top of `26cf9aa`, with all upstream and community contributors credited above. Future public updates will keep normal incremental commit history in this repository.
>
> See [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md) for full upstream attributions and bundled third-party library licenses (`Dear ImGui`, `cJSON`, `JSON5`, `UnityDoorstop`, `capnhook`).

---

## Summary of Major Developments

### 1. Chusan (32-bit & 64-bit) & In-Game ImGui Overlay
- Full `chusanhook` (32-bit) + `chusanamhook` (64-bit) support, LED15093 / VFD / slider / IO4 emulation, and window customization.
- Integrated D3D9 **ImGui Overlay** (`overlay/`, `chusanhook/chusan-panel.cpp`) with live inject log viewer, card/Aime overlay, screen resize controls, and runtime I/O control panel over shared memory IPC.

### 2. Multi-Backend I/O Multiplexers (`chuniio-mux` & `aimeio-mux`)
- **`chuniio-mux`** (`chuniio/chuniio-mux.c`): Chains multiple `chuniio`-compatible DLLs simultaneously, with lock-safe slider callback fan-in, per-board LED masking, and child-DLL `GetAsyncKeyState`/`GetKeyState` shielding to prevent duplicate Test/Service/Coin triggers when stacking multiple controllers.
- **`aimeio-mux` & `aime2x`** (`aimeio/`): Multi-reader Aime/FeliCa multiplexer and cross-process proxy (`board/aime-proxy.c`), with thread-safe `InitOnceExecuteOnce` initialization and non-busy-wait polling.
- **LED Output (`pipe` / `serial`)** (`chuniio/ledoutput.c`, `pipeimpl.c`, `serialimpl.c`): Event-driven `\\.\pipe\chuni_led` and OpeNITHM-compatible serial LED output with `SRWLOCK` synchronization.
- **Native Passthrough** (`chuniio/nativepassthrough.c`): Direct passthrough layer for native hardware interfaces.

### 3. Built-in Brokenithm Web & Livestream Overlay Suite
- Embedded HTTP + WebSocket/SSE server in `chuniio/brokenithm.c`:
  - **`/brokenithm`**: Web touch controller with Screen Wake Lock, Fullscreen toggle, and customizable JSON5 layouts.
  - **`/billboard`**: Real-time cabinet LED, Air sensor, 32-zone slider, and reader LED visualizer with `Flip X` / `Flip Y` options.
  - **`/obs`**: **120Hz SSE** OBS Browser Source overlay suite (`judgement`, `input`, `cab`, `hud`) driven by `EventSource` + `requestAnimationFrame`.
  - **`/remote`**: Remote runtime control panel for overlay/I/O plugins with drag-safe slider controls.
  - *Security note*: The Brokenithm HTTP server is designed for local / trusted LAN use. Do not expose its port to the public internet.

### 4. Modular Web Configurator (`web/chusan-config/`) & Segatools MCP Server (`tools/segatools-mcp/`)
- Split the `config.html` configurator into maintainable HTML/CSS/JS source modules (`web/chusan-config/`), bundled into a standalone single-file `config.html` during packaging via `scripts/build-config-html.py` (`make config-html`).
- Supports full-window drag-and-drop for `segatools.ini` (both local `file://` and hosted web), multi-language UI, and one-click OBS Browser Source URL copy helpers.
- **Segatools MCP Server** ([tools/segatools-mcp/README.md](tools/segatools-mcp/README.md)): Zero-dependency Python 3.9+ stdio MCP server that lets AI assistants (Claude Desktop, Cursor, VS Code, Antigravity, etc.) inspect and edit `segatools_custom.ini`, run config diagnostics, read live Brokenithm logs/status, generate OBS Browser Source URLs, and trigger Brokenithm remote controls.

### 5. Platform, VFS, COM Passthrough, and Unity Doorstop Improvements
- **VFS & E: Drive Protection** (`platform/vfs.c`): Prevents `E:`/`Y:` virtual AMFS/AppData redirection from mis-redirecting real game/Unity asset directories when the game itself resides on drive `E:`, and adds configurable `redirection0..7` prefix rules.
- **COM Port Hook & Passthrough** (`hooklib/custom_serial_hook.c`, `hooklib/path.c`): Supports both `CreateFileA` and `CreateFileW`, case-insensitive `COMx` matching, and `SRWLOCK`-protected handle tracking.
- **Timezone / DST Fix** (`platform/clock.c`): Adds `SetDynamicTimeZoneInformation` hook handling.
- **Unity Doorstop (`unityhook/`) & Modern Game Hooks**: Ported and hardened `unityhook` (hooking both main `.exe` and `UnityPlayer.dll`), wired into `mai2hook`, `mu3hook`, and `cmhook`, alongside `gfxhook` and full `aimeio` exports.

---

## Supported Game Hooks

* Chunithm (`chunihook`, `chusanhook`, `chusanamhook`)
* Maimai DX (`mai2hook`)
* Ongeki (`mu3hook`)
* Card Maker (`cmhook`)
* Initial D Arcade Stage Zero (`idzhook`)
* Project DIVA Arcade (`divahook`)

---

## Release Editions & Supported Controllers

### 1. GitHub Releases (100% Open-Source CI Builds)
- Automatically built from this repository via GitHub Actions.
- Includes all open-source core hooks, `chuniio-mux`, `aimeio-mux`, `aime2x`, `nativepassthrough` (native arcade / official hardware passthrough), `brokenithm` (Web / Android UDP / OBS / Remote), built-in keyboard `chuniio`, D3D9 ImGui Overlay, and the modular `config.html` configurator.
- Supports loading any standard third-party `chuniio` / `aimeio` DLL through the multiplexers (`chuniio-mux` / `aimeio-mux`), and gracefully skips missing optional/proprietary DLLs without crashing or blocking startup.

### 2. Full Distribution Bundle (Standard Release Channel)
- Built on top of the exact same open-source codebase, plus the vendor-derived proprietary controller IO driver (which cannot be open-sourced due to vendor-provided private base code).
- Provides out-of-the-box plug-and-play support for mainstream CHUNITHM controllers:
  - **TASOLLER** / **TASOLLER PLUS**
  - **Yubideck V2** / **Yubideck V3**
  - **GaoSan (YuanCon Laverita V2)** / **YuanCon Laverita V3**
  - **Shikari**

### 3. Integrated Open-Source Components & External Ecosystem
- **Bundled / Integrated Libraries**: `capnhook`, `Dear ImGui`, `cJSON`, `JSON5`, `UnityDoorstop` (see [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)).
- **Companion Apps & External Repositories**: `Brokenithm-iOS`, `AM Card Toolbox`, `Brokenithm-Android`, and `Project-HINATA/hinata-rs` (`aimeio_hinata`) — see [Companion Apps & Ecosystem](#companion-apps--ecosystem) below.

---

## Building

Recommended reproducible build using the Debian MinGW-w64 POSIX container:

```bash
make build-docker-posix
```

To rebuild the standalone `config.html` from `web/chusan-config/`:

```bash
make config-html
```

See [doc/development.md](doc/development.md) for native Meson/MinGW build setup.

---

## Contributions & Cross-Fork Reuse

- **Contributions are welcome**: Pull Requests and code-level issues (bug reports with logs/repros, fixes, compatibility improvements) are welcome. Please read [CONTRIBUTING.md](CONTRIBUTING.md) for accepted scope and guidelines.
- **Reuse in other forks is permitted**: You are welcome to copy, port, or adapt code and logic from this repository into other `segatools` forks, **provided that original authorship and attribution are preserved and not erased**.
- **Hardware / controller vendors are welcome**: If you are a controller manufacturer and would like your hardware protocol integrated for plug-and-play support, feel free to open a GitHub Issue or reach out to us directly.
- **Intentional cross-fork compatibility**: To keep compatibility with other `segatools` forks and ecosystem tools as smooth as possible, this fork intentionally adopts and maintains shared upstream interfaces and designs (such as standard `chuniio`/`aimeio` exports, `\\.\pipe\chuni_led` / serial LED output, and `unityhook` Doorstop support).

## Disclaimer

- This is an independent, non-commercial community project. It is **not affiliated with, endorsed by, sponsored by, or associated with SEGA CORPORATION**, any game publisher, or any hardware controller manufacturer.
- All trademarks, game titles, and product names (including SEGA, CHUNITHM, maimai, ONGEKI, Initial D, Project DIVA, Aime, etc.) are the property of their respective owners and are referenced solely for compatibility and identification purposes.
- This repository contains **no copyrighted game binaries, firmware, encryption keys, or proprietary assets**. All code is provided **"AS IS"** without warranty of any kind, for interoperability, research, and preservation purposes only.

## Companion Apps & Ecosystem

- **Brokenithm-iOS** (App Store): [Download on the App Store](https://apps.apple.com/us/app/brokenithm-ios/id6759626539) — iOS USB touch controller for CHUNITHM (connects directly to `brokenithm.dll` over USB when built with `libimobiledevice`).
- **AM Card Toolbox** (App Store): [Download on the App Store](https://apps.apple.com/us/app/am-card-toolbox/id6757983549) — iOS NFC card reader utility with zero-config LAN card scan (`UDP 40121`) and reader LED color sync.
- **Brokenithm-Android** (Third-party upstream): [tindy2013/Brokenithm-Android](https://github.com/tindy2013/Brokenithm-Android) — Android touch controller over LAN UDP (`UDP 52468`, works directly with `brokenithm.dll` without running a separate server).
- **Hinata (`aimeio_hinata`)** (Official repository): [Project-HINATA/hinata-rs](https://github.com/Project-HINATA/hinata-rs) — Official repository for Hinata card reader support; users can obtain the latest `aimeio_hinata` builds directly from upstream.

## LAN Zero-Config & Security Model

- **Intentional zero-config LAN & open integration design**: These local/LAN interfaces (Brokenithm HTTP/SSE/UDP, Aime UDP `40121`, LED pipe/subnet broadcast, shared-memory IPC, and Touch WebSocket) are **intentionally open for external companion apps, OBS streaming tools, and third-party programs to call and integrate with directly**. Keeping them passwordless and zero-config by default lets phone touch controllers, virtual card readers, and overlays work out-of-the-box on a home LAN without IP setup or manual pairing; on untrusted networks, tighten them on demand with `bindLocalOnly=1` / `ledBroadcast=0`.
- **Intended environment**: These network features are designed for **localhost or a trusted home LAN only**. Do **not** expose Brokenithm or AimeIO ports to the public internet or untrusted shared networks.
- **Built-in hardening options**:
  - `[brokenithm] bindLocalOnly=1`: Restricts Brokenithm HTTP/UDP listeners to `127.0.0.1` only (default `0`).
  - `[aime] ledBroadcast=0`: Disables LAN UDP broadcasts for reader LED color updates (default `1`).
  - `/api/remote/*` endpoints omit `Access-Control-Allow-Origin: *` and require an internal `X-Brokenithm-Remote: 1` header on state-changing system/network actions to block cross-site browser CSRF without affecting normal passwordless `/remote` usage.

## Scope & Support Policy

- **Why certain controller IO DLLs are excluded (and vendor neutrality)**: Those IO modules are modified from vendor-provided private source code, so the code itself cannot be open-sourced without authorization. However, the underlying communication protocols can be documented/open-sourced—if you genuinely need protocol references, feel free to reach out, and we may also consider publishing a separate clean-room implementation in the future. Staying neutral across all hardware vendors is a core principle here; supporting multiple vendors' controllers within the same unified driver/multiplexer architecture is itself a reflection of that neutrality.
- This repository contains **open-source code only** (excluding the vendor-derived IO drivers and private distribution overlays/presets).
- Issues and Pull Requests should be **code-level** (bug reports with logs/repros, patches, build fixes). End-user game setup or private server configuration support is not provided here.
