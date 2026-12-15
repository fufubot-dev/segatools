# Contributing to Segatools (fufubot fork) / 贡献指南

Thank you for your interest in contributing to this repository! Please review the scope and guidelines below before opening an issue or pull request.

感谢你对本仓库的关注与贡献！在提交 Issue 或 Pull Request 之前，请先阅读以下贡献范围与规范说明。

---

## Accepted Contribution Scope / 接受的贡献范围

We welcome Pull Requests and code-level issues in the following areas:

欢迎在以下方向提交 Pull Request 与代码级 Issue：

- **Hardware I/O & Controller / Reader Protocols / 手台与读卡器硬件 I/O 及协议对接**:
  - Open-source `chuniio` / `aimeio` drivers, multiplexer improvements (`chuniio-mux`, `aimeio-mux`, `nativepassthrough`), LED output (`pipe` / `serial`), and vendor-provided open protocol integrations.
- **Platform & System Compatibility Fixes / 平台与系统兼容性修复**:
  - VFS / drive-letter redirection, COM port passthrough, timezone/DST handling, window/display/rendering hooks (`gfxhook`, `unityhook`), and Windows compatibility fixes.
- **Overlay, Brokenithm & Livestreaming Tools / 悬浮层、Brokenithm 与直播工具**:
  - In-game ImGui overlay, Brokenithm Web/UDP/iOS/OBS overlays, remote control panel, and shared-memory IPC improvements.
- **Web Configurator, Build & Testing / 网页配置器、构建与测试**:
  - Modular `web/chusan-config/` UI/schema/i18n improvements, MinGW/Meson/Docker packaging, CI workflows, and automated tests.

---

## Out of Scope (Not Accepted) / 不接受的范围

To keep this project strictly focused on hardware interoperability, platform compatibility, and preservation, the following contributions will **not** be accepted:

为了保持本项目专注于硬件互操作性、平台兼容与研究保存，以下内容**不予接受**：

- **Gameplay / Game-Behavior Modification Hooks / 修改游戏本体玩法或行为的 Hook**:
  - No autoplay, judgement/timing/score tampering, unlock cheats, or patches that alter core game mechanics.
- **In-Game Text / Localization Patches / 修改游戏内部文案或汉化补丁**:
  - No translation hooks, text-replacement patches, or localized asset packs for game binaries.
- **Copyrighted or Unauthorized Material / 受版权保护或未经授权的内容**:
  - No copyrighted game binaries, firmware, encryption keys, private server presets/URLs, or unauthorized third-party proprietary source code.
- **End-User Setup & Private Server Support / 终端部署与私服配置求助**:
  - Issues must be code-level (reproducible bugs with logs/steps, patches, or hardware vendor protocol integration).

---

## Before Submitting a Pull Request / 提交 PR 前请确认

1. **Preserve Upstream Authorship / 保留上游署名**:
   - Keep all original copyright headers, authorship credits, and entries in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
2. **Verify Builds / 验证编译**:
   - Ensure modified C/C++ files compile cleanly under MinGW-w64 (32-bit and/or 64-bit, e.g. `make dist-posix` or `-fsyntax-only -Wall`).
   - If you edit `web/chusan-config/`, verify JS syntax (`node --check`) and rebuild `config.html` (`make config-html`).
3. **Redact Sensitive Information / 日志与数据脱敏**:
   - Never commit personal Aime card IDs, FeliCa IDm, Access Codes, private server URLs, or local user paths.
4. **Keep Changes Focused / 保持改动聚焦**:
   - Keep commits clean, scoped, and consistent with the surrounding code style.
