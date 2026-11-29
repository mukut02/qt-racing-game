#!/usr/bin/env python3
"""Generate docs/controls.md from data/keybindings.json (plan G17). Use --check to fail when the file is stale."""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def render() -> str:
    data = json.loads((ROOT / "data" / "keybindings.json").read_text())
    lines = [
        "# Controls",
        "",
        "Generated from `data/keybindings.json` by `tools/gen_controls_doc.py`. Edit the JSON, not this file.",
        "",
        "| Action | Desktop | Web | Gamepad (planned, G13) | Why they differ |",
        "|---|---|---|---|---|",
    ]
    for a in data["actions"]:
        cell = lambda keys: ", ".join(f"`{k}`" for k in keys) if keys else "-"
        lines.append(f"| {a['action']} | {cell(a['desktop'])} | {cell(a['web'])} | {a['gamepad'] or '-'} | {a.get('note', '')} |")
    lines += [
        "",
        "## Intended differences",
        "",
        "- The web client is the lighter client: it has one camera, no assists and no pause screen, so those rows have no web key.",
        "- Developer keys only work with `--dev` or `APEX_DEV=1` on desktop; the web client has none.",
        "- Gamepad bindings are a plan (G13) and are not wired yet.",
        "",
    ]
    return "\n".join(lines)


def main() -> int:
    target = ROOT / "docs" / "controls.md"
    text = render()
    if "--check" in sys.argv:
        if not target.exists() or target.read_text() != text:
            print("docs/controls.md is out of date; run tools/gen_controls_doc.py")
            return 1
        return 0
    target.write_text(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
