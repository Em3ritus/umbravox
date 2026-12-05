#!/usr/bin/env python3
"""Generate the v2 meter calibration themes (docs/superpowers/specs/2026-12-01-v2-meter-calibration-design.md).

    python3 tools/v2calib.py OUT

Writes, under OUT, one format-2 theme folder per block type the format has (cal-text, cal-value, ... cal-touchpad), plus
cal-value-x2 (one value block at scale 2: the scale-2 pixel weight), cal-empty (Scan with no blocks but a 44x44 invisible group: the per-frame floor) and standin (the built-in theme with six extra value blocks over
Scan's radar, the validation stand-in for a busy user theme).

A cal-<type> theme is the built-in theme with "start" set to the first screen that holds a top-level block of that
type (for group, the first with a bg, since a group without one draws nothing; a type that exists only inside a group: the first screen holding such a group), and that screen cut down to that
one block (or, for a child, the group around it with only that child). The chrome include is dropped from that screen,
so nothing else is drawn but the screen's background. The loader wants every engine screen present and reachable, so the other screens stay as they are and the start screen also gets a 44x44 group with no background (on_tap "menu"; nothing is drawn). `picture` has no block in the built-in theme: its theme puts one
100x100 picture on Scan, with a generated picture file (the repo's Example theme, docs/v2/examples/blocks-demo, has no
picture file of its own).

Check any folder with sim/v2_areas (the strict loader). tools/meterprobe_v2.py times the folders on the board.
"""
import copy
import json
import shutil
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILTIN = ROOT / "ui" / "v2" / "builtin"
TYPES = ["text", "value", "picture", "button", "group", "count", "badge", "channel", "radar", "spectrum", "list", "para",
         "map", "chart", "touchpad"]
PIC_W, PIC_H, PIC_FILE = 100, 100, "cal.art"
STANDIN_SOURCES = ["scan.channel", "wifi.count", "wifi5.count", "ble.count", "mesh.nodes", "gps.fix"]   # values that tick on Scan


def art_bytes(w=PIC_W, h=PIC_H):
    """A one-frame, 16-colour .art (ui/artpack.h; web/designer/js/artfmt.js artToBin): a diagonal ramp."""
    pal = [((i * 2) << 11) | ((i * 4) << 5) | (31 - i * 2) for i in range(16)]
    px = bytearray((w * h + 1) // 2)
    for i in range(w * h):
        v = ((i % w) + (i // w)) * 16 // (w + h)
        px[i >> 1] |= v if i & 1 else v << 4
    head = bytes([0x55, 0x56, 0x41, 0x52, 1, 0]) + struct.pack("<HHH", w, h, 1) + bytes([16, 0, 0, 0])
    return head + struct.pack("<16H", *pal) + struct.pack("<H", 50) + bytes(px)


def _load(name):
    return json.loads((BUILTIN / name).read_text())


def _first_screen_with(theme_screens, typ):
    """(screen id, the block to keep) for the first screen with a top-level block of typ; else the first group holding one."""
    for sid, scr in theme_screens:
        for b in scr["blocks"]:
            # a group draws only through its "bg": calibrate one that has one
            if b.get("type") == typ and (typ != "group" or "bg" in b):
                return sid, copy.deepcopy(b)
    for sid, scr in theme_screens:
        for b in scr["blocks"]:
            if b.get("type") == "group" and any(c.get("type") == typ for c in b.get("blocks", [])):
                g = copy.deepcopy(b)
                g["blocks"] = [c for c in g["blocks"] if c.get("type") == typ][:1]
                g.pop("on_tap", None)
                g.pop("on_hold", None)
                return sid, g
    raise SystemExit("the built-in theme has no %s block" % typ)


def _write(out, name, manifest, screens, sets, extra=None):
    d = Path(out) / name
    if d.exists():
        shutil.rmtree(d)
    (d / "screens").mkdir(parents=True)
    (d / "sets").mkdir()
    (d / "theme.json").write_text(json.dumps(manifest, indent=1) + "\n")
    for sid, scr in screens.items():
        (d / "screens" / (sid + ".json")).write_text(json.dumps(scr) + "\n")
    for sid, st in sets.items():
        (d / "sets" / (sid + ".json")).write_text(json.dumps(st) + "\n")
    for rel, data in (extra or {}).items():
        (d / rel).parent.mkdir(parents=True, exist_ok=True)
        (d / rel).write_bytes(data)


def generate(out):
    manifest = _load("theme.json")
    screens = {sid: _load("screens/%s.json" % sid) for sid in manifest["screens"]}
    sets = {sid: _load("sets/%s.json" % sid) for sid in manifest["sets"]}
    ordered = [(sid, screens[sid]) for sid in manifest["screens"]]

    def theme(label, start, replaced, art=None, hook=True):
        """The built-in theme with its start screen replaced. The loader wants every engine screen, each with a block,
        reachable from the start, so the other screens stay as they are and the start screen gets a 44x44 group (the smallest a tap may be; no
        background: nothing is drawn) with on_tap "menu", the way back into the built-in screens (hook False: the
        screen already has a block that does it)."""
        m = copy.deepcopy(manifest)
        m["name"] = label
        m["start"] = start
        if art:
            m["art"] = [art]
        replaced = dict(replaced)
        if hook:
            replaced["blocks"] = replaced["blocks"] + [{"type": "group", "rect": [436, 276, 44, 44], "on_tap": "menu"}]
        s = dict(screens)
        s[start] = replaced
        return m, s

    for typ in TYPES:
        if typ == "picture":
            continue
        sid, blk = _first_screen_with(ordered, typ)
        scr = dict(screens[sid])
        if typ == "group":
            blk["on_tap"] = "menu"
        if typ == "button" and not blk.get("label"):   # the meter charges a button for its label's ink: an unlabelled one has none to fit
            blk["label"] = "CALIBRATE"
            blk["scale"] = 2
        scr["blocks"] = [blk]
        m, s = theme("CAL " + typ.upper(), sid, scr, hook=typ != "group")
        _write(out, "cal-" + typ, m, s, sets)
    scan = dict(screens["scan"])        # cal-value-x2: the scale-2 value weight. Not the stand-in's source or rects: the stand-in is the held-out validation theme
    scan["blocks"] = [{"type": "value", "rect": [40, 140, 120, 24], "source": "power.battery", "scale": 2, "ink": "bright"}]
    m, s = theme("CAL VALUE X2", "scan", scan)
    _write(out, "cal-value-x2", m, s, sets)
    scan = dict(screens["scan"])
    scan["blocks"] = [{"type": "picture", "rect": [190, 110, PIC_W, PIC_H], "art": PIC_FILE}]
    m, s = theme("CAL PICTURE", "scan", scan, art=PIC_FILE)
    _write(out, "cal-picture", m, s, sets, extra={"art/" + PIC_FILE: art_bytes()})
    scan = dict(screens["scan"])
    scan["blocks"] = []
    m, s = theme("CAL EMPTY", "scan", scan)
    _write(out, "cal-empty", m, s, sets)
    scan = dict(screens["scan"])
    scan["blocks"] = list(scan["blocks"]) + [
        {"type": "value", "rect": [190, 60 + 30 * i, 200, 24], "source": src, "scale": 2, "ink": "bright", "when": "!scan.alert"}
        for i, src in enumerate(STANDIN_SOURCES)]   # hidden while an alert shows: they would cover the built-in's alert blocks
    m = copy.deepcopy(manifest)          # the whole built-in theme (chrome, every screen) plus the six values
    m["name"] = "STANDIN"
    s = dict(screens)
    s["scan"] = scan
    _write(out, "standin", m, s, sets)


def main(argv):
    if len(argv) != 1:
        print(__doc__, file=sys.stderr)
        return 1
    generate(argv[0])
    n = sum(1 for d in Path(argv[0]).iterdir() if d.is_dir() and (d.name.startswith("cal-") or d.name == "standin"))
    print("wrote %d themes to %s" % (n, argv[0]))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
