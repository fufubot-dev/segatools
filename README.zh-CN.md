# Segatools (fufubot fork)

[English](README.md) | 简体中文

面向 SEGA Nu / ALLS 平台游戏的加载器、Hook 与硬件 I/O 模拟工具集。

> 这个分支最开始的初衷很简单：就是想维护一套能让 CHUNITHM 手台尽量做到**即插即用**的实用方案。为了长期保持真机兼容性，主流的 **Yubideck**、**TASOLLER**、**TASOLLER Plus**、**高三（GaoSan）** 手台我手上都一直留着没有出掉。
>
> 经过长时间的考虑，我决定将这套代码在 `fufubot-dev` 下正式开源。围绕闭源构建产生的社区 drama 实在太多，而在如今的 AI 时代，对核心 Hook 和 I/O 工具坚持闭源本身也没有太大意义。部分手台 IO 驱动未包含在本仓库中，是因为其本质上基于厂商提供的私有代码修改，未获授权不应擅自公开再分发（详见下方[范围与支持说明](#范围与支持说明)）。本公开仓库后续也会与私有仓库保持常规的增量代码同步。

> **上游历史与致谢**
>
> 本仓库基于原作者 **Tau** 创建的原始 **Segatools**（Git 历史直接保留至 Tau 的上游提交 `26cf9aa`），并吸收、延续了整个 segatools 开源生态中众多社区贡献者的成果：
>
> - **原始 Segatools 上游（至 `26cf9aa`）**：**Tau**（原作者）、**icex2**、**Matt Bilker**、**Shiz**、**dogtopus**、**Bemani Witch**、**Karl**、**Will Toohey**、**Felix**、**James Liu**、**Sam Sun**、**seika1**。
> - **社区分支与贡献者**：**Fang Lu (`ilufang`)**、**samnyan**、**Sucareto / Sucaretto**、**Felix**、**MoeGrid**、**Bemani Witch**、**icex2**、**Treeskin**、**Spade Lushen**、**PollyBEAR**、**Raki Saionji**、**mahuyo**、**nerimoe**、**Kevin Trocolli (`Hay1tsme`)**、**kyoubate-haruka**、**Bottersnike**、**Kagamine Haku**、**zaphkito**。
> - **移植 / 适配模块**：**TeamTofuShop / dniel97**（`unityhook` Doorstop 集成、`chuniio` LED 管道/串口输出架构，以及新版 `gfxhook` / `mu3hook` / `cmhook` 兼容改进）。
> - **本分支主要开发**：**huajip**（Chusan 32/64 位集成、ImGui 悬浮层、`chuniio-mux` / `aimeio-mux` / `aime2x`、Brokenithm 网页端与 120Hz OBS 直播套件、`nativepassthrough`、模块化 `web/chusan-config` 配置页、VFS/COM/DST 健壮性修复）。
>
> **关于 Git 提交历史的说明**
>
> 本仓库完整保留了原作者 Tau 至 `26cf9aa` 的上游提交历史。此后的开发是在私有仓库中与第三方厂商授权的闭源手台驱动、私有发包脚本及内部工具一并进行的，这些内容无法公开再分发。为了避免通过原始 Git 历史泄露第三方闭源代码、私有基础设施信息或内部构建产物，开源部分在 `26cf9aa` 之上以干净的基线提交导出，并在上方完整保留了所有上游与社区贡献者署名。今后本公开仓库的更新都将保持正常的增量提交历史。
>
> 完整的上游署名与内置第三方开源库许可（`Dear ImGui`、`cJSON`、`JSON5`、`UnityDoorstop`、`capnhook`）请参阅 [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)。

---

## 主要开发与特性总结

### 1. Chusan（32 位 & 64 位）与游戏内 ImGui Overlay
- 完整支持 `chusanhook`（32 位）+ `chusanamhook`（64 位），包含 LED15093 / VFD / 滑条 / IO4 模拟与窗口自定义。
- 内置 D3D9 **ImGui 悬浮层**（`overlay/`、`chusanhook/chusan-panel.cpp`），提供实时注入日志查看、卡片/Aime 状态显示、画面缩放控制，以及基于共享内存 IPC 的运行时 I/O 控制面板。

### 2. 多后端 I/O 多路复用器（`chuniio-mux` & `aimeio-mux`）
- **`chuniio-mux`**（`chuniio/chuniio-mux.c`）：支持同时串联多个 `chuniio` 兼容 DLL，具备线程安全的滑条回调聚合、按板卡屏蔽 LED、以及子 DLL 的 `GetAsyncKeyState` / `GetKeyState` 屏蔽机制，防止多设备叠加时出现 Test/Service/Coin 重复触发。
- **`aimeio-mux` & `aime2x`**（`aimeio/`）：多读卡器 Aime/FeliCa 复用与跨进程代理（`board/aime-proxy.c`），采用线程安全的 `InitOnceExecuteOnce` 初始化与非忙等轮询。
- **LED 输出（`pipe` / `serial`）**（`chuniio/ledoutput.c`、`pipeimpl.c`、`serialimpl.c`）：基于事件驱动与 `SRWLOCK` 同步的 `\\.\pipe\chuni_led` 管道输出及 OpeNITHM 兼容串口灯光输出。
- **原生透传（`nativepassthrough`）**（`chuniio/nativepassthrough.c`）：面向原生硬件接口的直通层。

### 3. 内置 Brokenithm 网页端与直播 Overlay 套件
- `chuniio/brokenithm.c` 内嵌 HTTP + WebSocket / SSE 服务：
  - **`/brokenithm`**：网页触控手台，支持屏幕常亮（Wake Lock）、全屏切换与自定义 JSON5 布局。
  - **`/billboard`**：机台灯光、Air 传感器、32 区滑条与读卡器灯光的实时可视化面板，支持 X/Y 轴翻转。
  - **`/obs`**：基于 `EventSource` + `requestAnimationFrame` 的 **120Hz SSE** OBS 浏览器源直播套件（`judgement`、`input`、`cab`、`hud`）。
  - **`/remote`**：远程运行时插件控制面板，带滑条拖拽防打断保护。
  - *安全提示*：Brokenithm HTTP 服务仅面向本机或可信局域网使用，请勿将其端口暴露到公网。

### 4. 模块化网页配置器（`web/chusan-config/`）与 Segatools MCP Server（`tools/segatools-mcp/`）
- 将原本单文件的 `config.html` 拆分为可维护的 HTML/CSS/JS 源码模块（`web/chusan-config/`），并在打包阶段由 `scripts/build-config-html.py`（`make config-html`）合并为独立单文件。
- 支持本地 `file://` 与网页端全窗口拖放 `segatools.ini`、多语言界面，以及 OBS 浏览器源地址一键复制。
- **Segatools MCP Server**（[tools/segatools-mcp/README.md](tools/segatools-mcp/README.md)）：零依赖 Python 3.9+ stdio MCP 服务端，支持让 Claude Desktop、Cursor、VS Code、Antigravity 等 AI 助手直接读写 `segatools_custom.ini`、排查配置问题、查看实时日志与状态、生成 OBS 叠层链接以及控制 Brokenithm。

### 5. 平台层、VFS、COM 透传与 Unity Doorstop 改进
- **VFS 与 E 盘保护**（`platform/vfs.c`）：修复游戏本体位于 `E:` 盘时，虚拟 AMFS/AppData 规则误重定向真实游戏/Unity 资源目录的问题，并支持可配置的 `redirection0..7` 路径前缀重定向。
- **COM 口 Hook 与透传**（`hooklib/custom_serial_hook.c`、`hooklib/path.c`）：同时支持 `CreateFileA` 与 `CreateFileW`、大小写不敏感 `COMx` 匹配与 `SRWLOCK` 句柄追踪。
- **时区 / 夏令时修复**（`platform/clock.c`）：补全 `SetDynamicTimeZoneInformation` Hook 处理。
- **Unity Doorstop（`unityhook/`）与多游戏适配**：移植并加固 `unityhook`（同时 Hook 主程序与 `UnityPlayer.dll`），接入 `mai2hook`、`mu3hook` 与 `cmhook`，并补齐 `gfxhook` 与完整 `aimeio` 导出。

---

## 支持的游戏 Hook

* Chunithm（`chunihook`、`chusanhook`、`chusanamhook`）
* Maimai DX（`mai2hook`）
* Ongeki（`mu3hook`）
* Card Maker（`cmhook`）
* Initial D Arcade Stage Zero（`idzhook`）
* Project DIVA Arcade（`divahook`）

---

## 发行版区别与支持的手台

### 1. GitHub Releases（本仓库 CI 自动构建，100% 纯开源）
- 由本仓库 GitHub Actions 自动构建发布。
- 包含全部开源核心 Hook、`chuniio-mux`、`aimeio-mux`、`aime2x`、`nativepassthrough`（原生机台 / 官拆硬件透传）、`brokenithm`（网页端 / Android UDP / OBS / 远程控制）、内置键盘 `chuniio`、D3D9 ImGui 悬浮层以及模块化 `config.html` 配置页。
- 支持通过 `chuniio-mux` / `aimeio-mux` 直接挂载任意标准第三方 `chuniio` / `aimeio` DLL；若配置中引用了未包含的可选/闭源 DLL，多路复用器会自动优雅跳过，不会崩溃或阻断启动。

### 2. 完整整合发行包（常规发布渠道）
- 在上述完全一致的纯开源构建基础上，额外集成基于厂商私有底座与协议适配的闭源手台 IO 驱动（因涉及厂商私有底座代码，无法直接开源）。
- 开箱即插即用支持以下主流 CHUNITHM 手台：
  - **TASOLLER** / **TASOLLER PLUS**
  - **Yubideck V2** / **Yubideck V3**
  - **GaoSan（YuanCon Laverita V2）** / **YuanCon Laverita V3**
  - **Shikari**

### 3. 集成的开源组件与外部生态
- **内置 / 集成开源库**：`capnhook`、`Dear ImGui`、`cJSON`、`JSON5`、`UnityDoorstop`（详见 [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md)）。
- **配套客户端与外部仓库**：`Brokenithm-iOS`、`AM Card Toolbox`、`Brokenithm-Android`、`Project-HINATA/hinata-rs`（`aimeio_hinata`），详见下方[配套客户端与生态](#配套客户端与生态)。

---

## 编译构建

推荐使用 Debian MinGW-w64 POSIX 容器进行可复现构建：

```bash
make build-docker-posix
```

从 `web/chusan-config/` 重新打包单文件 `config.html`：

```bash
make config-html
```

本地 Meson/MinGW 构建说明请参阅 [doc/development.md](doc/development.md)。

---

## 贡献与跨 Fork 复用

- **欢迎贡献代码**：欢迎向本仓库提交 Pull Request 与代码级 Issue（附带日志或复现步骤的 Bug 报告、修复补丁、兼容性改进）。贡献范围与规范请参阅 [CONTRIBUTING.md](CONTRIBUTING.md)。
- **允许其他 Fork 复用**：欢迎将本仓库的代码与逻辑复制、移植或适配到其他 `segatools` fork 中，**只要保留原有署名与出处、不抹除作者信息即可**。
- **欢迎手台厂商对接协议**：如果你是手台/控制器厂商，希望将自家手台的通讯协议集成进来以获得即插即用支持，欢迎直接在本仓库提交 Issue 或联系我们。
- **刻意保持跨 Fork 兼容**：为了尽可能保证与其他 `segatools` fork 及周边生态工具的兼容性，本分支在开发时有意沿用并补充了多项上游共享设计（如标准 `chuniio` / `aimeio` 导出接口、`\\.\pipe\chuni_led` 管道与串口 LED 输出、`unityhook` Doorstop 支持等）。

## 免责声明

- 本项目为独立的非商业社区开源项目，**与 SEGA CORPORATION（世嘉）、任何游戏发行商或任何手台硬件厂商均无任何隶属、授权、赞助或合作关系**。
- 文中提及的所有商标、游戏名称与产品名称（包括但不限于 SEGA、CHUNITHM、maimai、ONGEKI、Initial D、Project DIVA、Aime 等）均归其各自权利人所有，仅用于兼容性说明与识别。
- 本仓库**不包含任何受版权保护的游戏文件、固件、密钥或专有资产**。所有代码按 **“现状（AS IS）”** 提供，不附带任何明示或暗示的担保，仅供互操作性研究与硬件兼容维护使用。

## 配套客户端与生态

- **Brokenithm-iOS**（App Store）：[App Store 下载](https://apps.apple.com/us/app/brokenithm-ios/id6759626539) — iOS 端 USB 触控手台（配合带 `libimobiledevice` 支持的 `brokenithm.dll` 可通过 USB 直连，无需另开中转服务）。
- **AM Card Toolbox**（App Store）：[App Store 下载](https://apps.apple.com/us/app/am-card-toolbox/id6757983549) — iOS 端 NFC 读卡工具，支持局域网零配置刷卡（`UDP 40121`）与读卡器 LED 灯光同步。
- **Brokenithm-Android**（第三方上游）：[tindy2013/Brokenithm-Android](https://github.com/tindy2013/Brokenithm-Android) — Android 端局域网 UDP 触控手台（`UDP 52468`，可直接连接 `brokenithm.dll`，无需额外启动服务端）。
- **Hinata（`aimeio_hinata`）**（官方仓库）：[Project-HINATA/hinata-rs](https://github.com/Project-HINATA/hinata-rs) — Hinata 读卡器官方仓库，用户可直接从上游获取最新版 `aimeio_hinata`。

## 局域网零配置广播与安全说明

- **刻意开放的局域网零配置与第三方集成接口**：这些本地/局域网接口（Brokenithm HTTP/SSE/UDP、Aime UDP `40121`、LED 管道/子网广播、共享内存 IPC、Touch WebSocket）都是**有意开放给外部配套 App、OBS 直播工具和第三方程序直接调用与集成的**，因此默认保持免鉴权与“零配置、免填 IP、免配对”的开箱即用体验；在不可信网络环境下可通过 `bindLocalOnly=1` / `ledBroadcast=0` 按需收紧。
- **适用前提**：上述网络功能仅面向**本机或可信家庭局域网**使用，请勿将 Brokenithm 或 AimeIO 端口暴露到公网或不可信的公共/共享网络环境中。
- **内置安全加固选项**：
  - `[brokenithm] bindLocalOnly=1`：将 Brokenithm 的 HTTP/UDP 监听限制为仅绑定 `127.0.0.1`（默认 `0`）。
  - `[aime] ledBroadcast=0`：关闭读卡器 LED 颜色的局域网 UDP 广播（默认 `1`）。
  - `/api/remote/*` 接口默认不返回 `Access-Control-Allow-Origin: *`，且对系统/网络变更接口内置了 `X-Brokenithm-Remote: 1` 请求头校验，可在不影响 `/remote` 正常免密使用的前提下防止浏览器跨站 CSRF 攻击。

## 范围与支持说明

- **关于部分手台 IO 未开源与保持厂商中立的说明**：这部分 IO 代码无法开源，是因为其本质上基于厂商提供的私有代码修改，未获授权不能擅自公开源码；但通讯协议本身是可以公开/开源的，如果确实有需要可以直接联系我，后续也可能考虑基于公开协议单独建仓开源。对各家手台厂商保持中立一直是这里的原则——在同一个 DLL / 复用架构中同时支持多家厂商的手台，本身就是这一点的体现。
- 本仓库**仅包含开源代码**，不包含上述基于厂商私有代码修改的 IO 驱动及私有发包/外部预设。
- Issue 与 PR 请聚焦于**代码层面**；本仓库不提供终端游戏环境部署或私服配置支持。
