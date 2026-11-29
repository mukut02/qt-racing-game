"""G17: the controls doc is generated from data/keybindings.json, and the desktop key handler must still match it."""
import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def test_controls_doc_is_current():
    r = subprocess.run([sys.executable, str(ROOT / "tools" / "gen_controls_doc.py"), "--check"], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout


def test_every_desktop_letter_and_function_key_is_handled():
    src = (ROOT / "src" / "ui" / "InputHandling.cpp").read_text()
    handled = set(re.findall(r"Qt::Key_(\w+)", src))
    data = json.loads((ROOT / "data" / "keybindings.json").read_text())
    missing = []
    for a in data["actions"]:
        for k in a["desktop"]:
            if re.fullmatch(r"[A-Z]", k) or re.fullmatch(r"F\d+", k):
                name = k
            elif k in ("Up", "Down", "Left", "Right", "Space", "Enter"):
                name = k
            elif k == "Esc":
                name = "Escape"
            else:
                continue  # ranges and punctuation are listed in the doc only
            if name not in handled:
                missing.append((a["id"], k))
    assert not missing, f"documented but not handled: {missing}"


def test_actions_are_unique_and_have_a_desktop_or_web_key():
    data = json.loads((ROOT / "data" / "keybindings.json").read_text())
    ids = [a["id"] for a in data["actions"]]
    assert len(ids) == len(set(ids))
    for a in data["actions"]:
        assert a["desktop"] or a["web"], a["id"]


def test_colour_blind_palette_stays_distinguishable():
    """G15: the colour-blind HUD palette has no confusable pair under protanopia or deuteranopia; the default one does."""
    sys.path.insert(0, str(ROOT / "tools"))
    import cvd_check

    worst_cb, _, _ = cvd_check.worst_pair(cvd_check.PALETTES["colour-blind"])
    worst_default, _, _ = cvd_check.worst_pair(cvd_check.PALETTES["default"])
    assert worst_cb >= cvd_check.LIMIT
    assert worst_default < cvd_check.LIMIT  # proves the checker would catch a bad palette
