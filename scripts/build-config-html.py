#!/usr/bin/env python3
"""Bundle web/chusan-config/ into a single self-contained config.html file."""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import sys


LINK_CSS_RE = re.compile(
    r'^([ \t]*)<link\s+[^>]*rel=["\']stylesheet["\'][^>]*href=["\']([^"\']+)["\'][^>]*/?>[ \t]*$',
    re.MULTILINE,
)
SCRIPT_SRC_RE = re.compile(
    r'^([ \t]*)<script\s+[^>]*src=["\']([^"\']+)["\'][^>]*>\s*</script>[ \t]*$',
    re.MULTILINE,
)


def indent_block(text: str, indent: str) -> str:
    if not indent:
        return text
    return "\n".join((indent + line if line else "") for line in text.splitlines())


def escape_inline_script(js: str) -> str:
    # Prevent accidental closing of the inline <script> element.
    return re.sub(r"</script", r"<\/script", js, flags=re.IGNORECASE)


def escape_inline_style(css: str) -> str:
    return re.sub(r"</style", r"<\/style", css, flags=re.IGNORECASE)


def bundle_html(entry_html: pathlib.Path, server_presets: list | None = None) -> str:
    base_dir = entry_html.parent
    html = entry_html.read_text(encoding="utf-8")

    def replace_css(match: re.Match[str]) -> str:
        indent, href = match.group(1), match.group(2)
        if re.match(r"^(https?:)?//", href):
            return match.group(0)
        css_path = (base_dir / href).resolve()
        if not css_path.is_file():
            raise FileNotFoundError(f"Stylesheet not found: {href} ({css_path})")
        css = escape_inline_style(css_path.read_text(encoding="utf-8").strip("\r\n"))
        return f"{indent}<style>\n{indent_block(css, indent + '    ')}\n{indent}</style>"

    html = LINK_CSS_RE.sub(replace_css, html)

    # Merge consecutive local <script src="..."> tags into a single <script> block.
    lines = html.splitlines()
    out_lines: list[str] = []
    script_chunks: list[str] = []
    script_indent = ""

    def flush_scripts() -> None:
        nonlocal script_chunks, script_indent
        if not script_chunks:
            return
        merged = ";\n\n".join(script_chunks)
        out_lines.append(f"{script_indent}<script>")
        out_lines.append(indent_block(merged, script_indent + "    "))
        out_lines.append(f"{script_indent}</script>")
        script_chunks = []
        script_indent = ""

    injected_presets = False

    for line in lines:
        m = SCRIPT_SRC_RE.match(line)
        if m and not re.match(r"^(https?:)?//", m.group(2)):
            indent, src = m.group(1), m.group(2)
            js_path = (base_dir / src).resolve()
            if not js_path.is_file():
                raise FileNotFoundError(f"Script not found: {src} ({js_path})")
            if not script_chunks:
                script_indent = indent
                if server_presets and not injected_presets:
                    presets_json = escape_inline_script(
                        json.dumps(server_presets, ensure_ascii=False, indent=4)
                    )
                    script_chunks.append(
                        f"// --- injected server presets ---\nwindow.__SEGATOOLS_SERVER_PRESETS__ = {presets_json}"
                    )
                    injected_presets = True
            js = escape_inline_script(js_path.read_text(encoding="utf-8").strip("\r\n"))
            script_chunks.append(f"// --- {src} ---\n{js}")
        else:
            flush_scripts()
            out_lines.append(line)

    flush_scripts()
    return "\n".join(out_lines) + "\n"


def main(argv: list[str]) -> int:
    repo_root = pathlib.Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--src",
        type=pathlib.Path,
        default=repo_root / "web" / "chusan-config" / "index.html",
        help="Entry HTML file (default: web/chusan-config/index.html)",
    )
    parser.add_argument(
        "--out",
        type=pathlib.Path,
        action="append",
        required=True,
        help="Output single-file HTML path (may be passed multiple times)",
    )
    parser.add_argument(
        "--server-presets",
        type=pathlib.Path,
        default=None,
        help="Optional JSON file of server presets to inline (auto-loads server-presets.local.json or private/server-presets.json if present)",
    )
    args = parser.parse_args(argv)

    presets_path = args.server_presets
    if presets_path is None:
        for candidate in (
            repo_root / "server-presets.local.json",
            repo_root / "private" / "server-presets.json",
        ):
            if candidate.is_file():
                presets_path = candidate
                break

    server_presets = None
    if presets_path is not None:
        server_presets = json.loads(presets_path.read_text(encoding="utf-8"))
        if not isinstance(server_presets, list):
            raise ValueError(f"Server presets JSON must be a list: {presets_path}")
        print(f"Loaded {len(server_presets)} server preset(s) from {presets_path}")

    bundled = bundle_html(args.src, server_presets=server_presets)
    for out_path in args.out:
        out_path.parent.mkdir(parents=True, exist_ok=True)
        with out_path.open("w", encoding="utf-8", newline="\n") as f:
            f.write(bundled)
        print(f"Bundled {args.src} -> {out_path} ({len(bundled.encode('utf-8'))} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
