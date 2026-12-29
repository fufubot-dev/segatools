# segatools-mcp

Zero-dependency **Python 3.9+** stdio MCP server for configuring, inspecting, and controlling **Segatools (CHUNITHM / Brokenithm)**.

零依赖 **Python 3.9+** stdio MCP 服务，用于配置检查、安全修改与 Brokenithm 实时控制/排障。

---

## Features / 功能列表

| Tool | Description / 说明 |
| --- | --- |
| `inspect_config` | Merges `segatools.example.ini` + `segatools_custom.ini` (and diffs `segatools.ini` if present), reports overrides and diagnostics: missing mux DLLs, `dipsw2 != dipsw3`, non-numeric boolean values read as `0` by Win32 `GetPrivateProfileIntW`, `E:` drive protection, `[brokenithm]` ports & `bindLocalOnly`, `[aime] ledBroadcast` & UDP `40121` exposure, and VFS paths. |
| `set_custom_config` | Updates or inserts a key in `segatools_custom.ini` (creates the file with UTF-8 BOM for PowerShell 5.1 compatibility if missing), preserving comments & formatting. Deduplicates repeated keys/sections to match `prepare-config.ps1`, normalizes boolean strings on known boolean keys to `1`/`0`, refuses non-UTF-8/BOM-less UTF-16 files to prevent corruption, and never touches `segatools.example.ini`. |
| `get_game_logs` | Queries up to the last 40 log lines from `GET /api/remote/logs` (with `X-Brokenithm-Remote: 1`). Shows raw logs by default for local troubleshooting; pass `redact_cards: true` to mask card IDs, IDm, UID, CRD, and 20-digit Access Codes before sharing. |
| `get_live_status` | Queries real Brokenithm endpoints: `GET /api/remote/state`, `GET /api/judgement/data`, and `GET /api/billboard/state`. Supports optional `redact_cards: true` to mask reader access codes, card IDs, and `controls[].text`. |
| `send_remote_action` | Calls `GET /api/remote/system`, `/api/remote/network`, `/api/remote/plugin-command`, `/api/remote/screen-resize`, `/api/remote/card-command` (`1..9`, where `9=CLEAR`), and `/api/remote/reader-command` (sends `X-Brokenithm-Remote: 1`). Destructive actions (`restart`, `exit`, and disabling `web` with `value: 0`) require strict JSON boolean `confirm: true`. |
| `list_obs_urls` | Generates ready-to-paste OBS Browser Source URLs for `/obs?widget=judgement|input|cab|hud`, `/obs`, and `/billboard`. |

## Privacy & Security Notes / 隐私与安全说明

> **Important / 隐私提示**: `redact_cards` defaults to `false` in `get_game_logs` and `get_live_status` for convenient local troubleshooting. This means any card IDs, IDm, or Access Codes present in your logs/reader state **will be sent to the current LLM/chat context** unless you pass `redact_cards: true`. Always use `redact_cards: true` when sharing logs externally.
>
> `redact_cards` 默认为 `false`（方便本机排障和查卡），这意味着日志/读卡器状态中的卡号默认会发送给当前对话模型；需要脱敏或对外分享日志时请显式传入 `redact_cards: true`。

- **SSRF protection**: Live HTTP tools accept only `http://` URLs targeting `localhost`, loopback (`127.0.0.0/8`, `::1`), or private RFC1918 / ULA LAN IPs (`10.0.0.0/8`, `172.16.0.0/12`, `192.168.0.0/16`, `fc00::/7`). Public IPs, leading-zero IPv4 octets (e.g. `010.8.8.8`), link-local metadata IPs (`169.254.x.x`), non-local hostnames, credentials in URLs, and redirects are rejected.
- **Strict boolean validation**: Destructive confirmation (`confirm: true`) and boolean tool arguments reject non-boolean values (e.g., string `"false"` never evaluates to `true`).
- **Safe config writes**: `set_custom_config` only writes `segatools_custom.ini` directly inside `game_dir`, rejects symlinks, path traversal, `[`-prefixed keys, and newline injection, preserves existing UTF-8/UTF-16-BOM encodings, refuses ANSI/GBK rewrite to prevent mojibake, and writes atomically.
- **Brokenithm web server**: Requires `[brokenithm] webServer=1` in `segatools_custom.ini`. Setting `[brokenithm] bindLocalOnly=1` restricts Brokenithm HTTP/UDP to localhost (note: LAN mobile web touch and Android UDP will stop working, and `aimeio` UDP `40121` still listens on `INADDR_ANY`).

## MCP Client Configuration / 客户端配置

No `pip install` needed — requires only Python 3.9+.

Copy into your Claude Desktop (`claude_desktop_config.json`), Cursor (`.cursor/mcp.json`), or Antigravity MCP config, replacing `<path-to-segatools>` with your local checkout path:

```json
{
  "mcpServers": {
    "segatools": {
      "command": "python",
      "args": ["-B", "<path-to-segatools>/tools/segatools-mcp/server.py"]
    }
  }
}
```

> **Windows tip**: If `python` is not on your `PATH`, replace `"python"` with the full path to `python.exe` (or `"py"` with `["-3", "-B", "<path-to-segatools>/tools/segatools-mcp/server.py"]`).
>
> **中文提示**：无需安装任何第三方包。若系统找不到 `python`，请改用 `python.exe` 的完整路径。`-B` 可避免生成 `__pycache__/`。

## Testing / 自测命令

```powershell
python -B -m py_compile tools\segatools-mcp\server.py tools\segatools-mcp\test_server.py
python -B -m unittest discover -s tools\segatools-mcp -v
```
