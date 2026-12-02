#!/usr/bin/env python3
"""Time the v2 calibration themes on a board (docs/superpowers/specs/2026-12-01-v2-meter-calibration-design.md).

    python3 tools/v2calib.py OUT
    ~/.platformio/penv/bin/python tools/meterprobe_v2.py --port /dev/ttyACM0 --themes OUT --runs 3 --seconds 15 --out cal.csv
    ~/.platformio/penv/bin/python tools/meterprobe_v2.py --port /dev/ttyACM0 --themes OUT --validate --out val.csv

Needs the v2 runner build on the Waveshare (env ws-c5-35-v2): FRAMELOG prints "[fv2] s <screen> d <drawn> c <compose us>"
for every v2-owned frame and V2REDRAW makes every frame a full repaint. Per theme and run the probe installs the folder
(tools/sdput.py's protocol), selects it (/themes/v2.txt), reboots, turns FRAMELOG on, sends OMENSDEMO and MESHDEMO (the bench rows every list screen shows; RAM only, gone at the next reboot) and turns V2REDRAW on, drops 2 s, collects
--seconds of [fv2] rows, turns both off, selects the built-in theme again and deletes the folder. Rows go to --out:

    theme,run,screen,drawn,compose_us,band,ovl,parts,passes,touch,live

band is 0 for a full-screen row, else the rows of the band the run repainted (V2REDRAW 1 y0 y1: full width, y0..y1 inclusive);
ovl is the calibrated block's pixels inside that band (0 for a full row and for cal-empty). Every cal theme is timed twice,
full screen and at one band through the middle of its block (band_for: a quarter of the screen high, or half the block's
height when the block is shorter than that, so the block still has rows outside it): the fit (tools/meterfit_v2.py)
needs both to tell the per-frame cost F from the per-pixel weights. A CSV without the two columns is a full-only one.

Per-pass cost (the meter's pass term): every cal theme is also timed at one rect (rect_for: the band's rows, the block's box
columns centred, at most 240 wide) repainted as parts = 1 and as parts = 8 equal column regions ("V2REDRAW 1 y0 y1 x0 x1 n"; the
board echoes "v2redraw: on y0 y1 x0 x1 n"): the same pixels, 8 times the compose calls. Such a row has band = the rect's rows and
parts = 1 or 8; parts is 0 for a full or band row. passes = the compose calls one frame makes (pass_counts, the meter's own walk
of 16-row strips and column regions; the cal-radar rect runs send "V2SWEEP 0" first, which freezes the Scan sweep that would repaint its own wedge every frame, and a board that does not echo "v2sweep: off" skips the run) and touch = those whose rect overlaps the measured block's box (0 for cal-empty). A text,
value or button block touches on its box while ovl stays on its ink. rect_for refuses a theme whose rect would overlap another
block's box (the tap-hook group included) or be under 16 columns wide.

    ... meterprobe_v2.py --port P --themes DIR --out rect.csv --rect-only     only the rect pairs (add to an earlier CSV)
    ... meterprobe_v2.py --annotate cal.csv --themes DIR --out cal2.csv       add parts, passes, touch to an older CSV
                                                                              (full and band rows; needs no board)

A run is KEPT only when the board really ran that theme: the console's DIAG event log shows this boot logged
`v2: <folder>: loaded "<name>"` (device/v2dev.cpp; the screen number alone cannot tell, the built-in theme also starts
on Scan); and every frame's screen is the theme's start screen (an
uinav::Screen number, read from the theme folder and ui/router.h) and, under V2REDRAW, the frames cover at least 90% of
the 480x320 panel. Otherwise the board refused the theme and fell back to the built-in one: the run is reported and
SKIPPED, never recorded under the theme's name, and the exit code is 1.

--validate: no V2REDRAW, --seconds 60 unless given, themes = built-in (selection removed), example (docs/v2/examples/
blocks-demo) and standin (from --themes); prints the mean compose time per frame and the percentage of the built-in's.
--runs N applies (default 1).

--live FOLDER...: the same live timing for any theme folders (no --themes needed): built-in first, then each folder under its
folder name; --seconds 60, --runs default 2; prints the same mean and percentage. Every live row (--live and --validate) ends in
live = 1, which the fit (tools/meterfit_v2.py) reads to keep live rows out of the cal rows; the column is 0 elsewhere and an
older CSV without it reads as 0.
Opening the port resets the board: close serial monitors first.
"""
import argparse
import csv
import importlib.util
import json
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PANEL_PX = 480 * 320
MIN_COVER = 0.9
_FV2 = re.compile(r"^\[fv2\] s (-?\d+) d (\d+) c (\d+)$")


def parse_fv2(text):
    """The complete [fv2] rows in a console transcript (a last line with no newline may be cut off: dropped)."""
    lines = text.split("\n")
    if not text.endswith("\n"):
        lines = lines[:-1]
    rows = []
    for line in lines:
        m = _FV2.match(line.rstrip("\r"))
        if m:
            s, d, c = (int(x) for x in m.groups())
            rows.append({"screen": s, "drawn": d, "compose_us": c})
    return rows


def judge(frames, expect_screen, redraw, min_px=None, max_px=None):
    """(True, "") when the frames show the board ran the theme; else (False, reason). A board that refused the theme runs the
    built-in one (Scan, screen 0): a frame on any other screen than the expected one is a fallback."""
    if not frames:
        return False, "no frames"
    wrong = sorted({f["screen"] for f in frames if f["screen"] != expect_screen})
    if wrong:
        return False, "fallback: frames on screen %s, expected %d (the board refused the theme?)" % (
            ",".join(str(w) for w in wrong), expect_screen)
    if redraw:
        ds = sorted(f["drawn"] for f in frames)
        med = ds[len(ds) // 2]       # the median: one stray partial frame does not waste a run
        need = MIN_COVER * PANEL_PX if min_px is None else min_px
        if med < need:
            return False, "V2REDRAW frames cover only %d px (needs %d)" % (med, need)
        if min_px is not None and med >= PANEL_PX // 2:      # a band run: full-size frames mean the firmware ignored the band
            return False, "band run, but frames are full-size (%d px): firmware without V2REDRAW band support?" % med
        if max_px is not None and med > max_px:      # a rect run: the rect's own strips, not the band's full-width rows
            return False, "rect run lost: frames cover %d px, over the rect's %d: the board repainted full-width rows (the rect was ignored)" % (med, max_px)
    return True, ""


_ELOG = re.compile(r"^(\d{10}) (?:INFO|WARN|ERR ) v2: (.*)$")


def theme_loaded(diag, folder):
    """(True, "") when the board's event log (the console's DIAG dump, "UUUUUUUUUU LVL tag: msg", the file keeps earlier
    boots) shows that THIS boot loaded theme folder `folder`. `diag` is None when the dump did not end (truncated: it
    may lack the current boot and hold an older one's success): not proven. The current boot starts at the LAST
    `boot: umbravox build` line (device/elog.cpp begin(), logged before v2dev::boot()); after it, the last `v2` event
    must be `<folder>: loaded "<name>"` (device/v2dev.cpp). A refusal, no v2 event, no boot line or another folder
    means the board runs the built-in theme (which also draws Scan, s 0, full frames under V2REDRAW)."""
    if diag is None:
        return False, "DIAG dump incomplete (no END marker): the theme load is not proven"
    lines = [l.rstrip("\r") for l in diag.split("\n")]
    boots = [i for i, l in enumerate(lines) if re.match(r"^\d{10} \w+ +boot: umbravox build ", l)]
    if not boots:
        return False, "no boot line in the DIAG dump: this boot's events are not shown"
    msgs = [m.group(2) for l in lines[boots[-1]:] for m in [_ELOG.match(l)] if m]
    if not msgs:
        return False, "no v2 event in this boot's log (the theme was not loaded)"
    last = msgs[-1]
    if last.startswith('%s: loaded "' % folder):
        return True, ""
    return False, "fallback: the board logged %r, not a load of %s (the theme was refused)" % (last, folder)


CSV_HEAD = ["theme", "run", "screen", "drawn", "compose_us", "band", "ovl", "parts", "passes", "touch", "live"]


def csv_rows(theme, run, frames, band=None, parts=0, counts=(0, 0), live=False):
    """band: None (a full-screen run) or (rows of the band, the block's pixels inside it); parts: 0, or the rect run's column
    regions; counts: (passes, touch) per frame (pass_counts); live: the row is from a live run (no V2REDRAW), 1 in the last column."""
    b = list(band) if band else [0, 0]
    return [[theme, run, f["screen"], f["drawn"], f["compose_us"]] + b + [parts, counts[0], counts[1], int(live)] for f in frames]


PANEL_W, PANEL_H = 480, 320
BAND_ROWS = 80          # a quarter of the panel's height


def cal_type(folder):
    """The block type a cal folder measures: cal-<type> or cal-<type>-x2 (the scale-2 pass of that type) -> <type>; cal-empty -> empty."""
    name = Path(folder).name
    if not name.startswith("cal-"):
        raise SystemExit("%s: not a cal-<type> folder" % name)
    name = name[4:]
    return name[:-3] if name.endswith("-x2") else name


def parse_ink(text, typ):
    """(x, y, w, h) of the first `ink <typ> x y w h` line of v2_areas output (its text, value and button blocks), else None."""
    for line in text.splitlines():
        p = line.split()
        if len(p) == 6 and p[0] == "ink" and p[1] == typ:
            return tuple(int(v) for v in p[2:])
    return None


def ink_rect(folder):
    """The ink rect of the folder's calibrated block as the meter charges it (sim/v2_areas), or None for a type charged by its box."""
    exe = ROOT / "sim" / "v2_areas"
    r = subprocess.run([str(exe), str(folder)], capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit("%s: v2_areas failed: %s" % (folder, r.stderr.strip()))
    return parse_ink(r.stdout, cal_type(folder))


def band_for(folder, ink=None):
    """(y0, y1 inclusive, rows, block px inside the band) for a cal theme: the band runs through the middle of the calibrated
    block (the first block of the type named by the folder, cal-<type>; cal-empty: the middle of the panel, no block).
    80 rows, or half the block's height when it is shorter (then the block still has rows outside the band: two sizes of it).
    ink: the (x, y, w, h) the meter charges for a text, value or button block (ink_rect); the overlap is then the ink's, so
    it is in the same unit as the area the fit divides by (and so is the band: through the middle of the ink, half its height)."""
    folder = Path(folder)
    typ = cal_type(folder)
    if typ == "empty":
        y0 = (PANEL_H - BAND_ROWS) // 2
        return y0, y0 + BAND_ROWS - 1, BAND_ROWS, 0
    start = json.loads((folder / "theme.json").read_text())["start"]
    blocks = json.loads((folder / "screens" / (start + ".json")).read_text())["blocks"]
    blk = next((b for b in blocks if b.get("type") == typ), None)
    if blk is None:
        raise SystemExit("%s: no %s block on its start screen" % (folder, typ))
    x, y, w, h = blk["rect"]
    bx, by, bw, bh = ink if ink else (x, y, w, h)       # a text-like block's band is cut on its ink (a box much taller than the ink would swallow it)
    rows = min(BAND_ROWS, max(2, bh // 2))
    y0 = max(0, min(PANEL_H - rows, by + bh // 2 - rows // 2))
    y1 = y0 + rows - 1
    rows_in = max(0, min(by + bh, y1 + 1) - max(by, y0))
    cols_in = max(0, min(bx + bw, PANEL_W) - max(bx, 0))
    return y0, y1, rows, rows_in * cols_in


STRIP = 16
RECT_MAX_W, RECT_MIN_W = 240, 16


def _blocks(folder):
    """The top-level blocks of a cal theme's start screen."""
    folder = Path(folder)
    start = json.loads((folder / "theme.json").read_text())["start"]
    return json.loads((folder / "screens" / (start + ".json")).read_text())["blocks"]


def measured_box(folder):
    """(x, y, w, h) of the cal theme's calibrated block (the first of the type named by the folder), None for cal-empty."""
    typ = cal_type(folder)
    if typ == "empty":
        return None
    blk = next((b for b in _blocks(folder) if b.get("type") == typ), None)
    if blk is None:
        raise SystemExit("%s: no %s block on its start screen" % (folder, typ))
    return tuple(blk["rect"])


def rect_for(folder, ink=None):
    """(y0, y1, x0, x1) inclusive of the cal theme's rect run: the rows are band_for's; the columns are the measured block's box
    columns clipped to the panel, centred, at most 240 wide (a rect as wide as the panel composes as rows, not regions: Runner::
    regions) and at least 16; cal-empty: 120..359. SystemExit when another block's box (the tap-hook group too) overlaps the rect,
    or the columns are under 16 wide."""
    folder = Path(folder)
    y0, y1 = band_for(folder, ink)[:2]
    box = measured_box(folder)
    if box is None:
        x0, x1 = 120, 359
    else:
        lo, hi = max(0, box[0]), min(PANEL_W, box[0] + box[2])
        w = min(RECT_MAX_W, hi - lo)
        if w < RECT_MIN_W:
            raise SystemExit("%s: the block's box is only %d columns on the panel (a rect needs at least %d)" % (folder, max(0, hi - lo), RECT_MIN_W))
        x0 = lo + (hi - lo - w) // 2
        x1 = x0 + w - 1
    typ = cal_type(folder)
    blocks = _blocks(folder)
    mine = next((b for b in blocks if b.get("type") == typ), None) if typ != "empty" else None
    for b in blocks:
        if b is mine:
            continue
        bx, by, bw, bh = b["rect"]
        if bx < x1 + 1 and bx + bw > x0 and by < y1 + 1 and by + bh > y0:
            raise SystemExit("%s: a %s block's box (%d,%d %dx%d) overlaps the rect (cols %d..%d, rows %d..%d): its passes would be "
                             "charged to the measured block" % (folder, b.get("type"), bx, by, bw, bh, x0, x1, y0, y1))
    return y0, y1, x0, x1


def rect_ovl(folder, rect, ink=None):
    """The block's pixels inside the rect: the ink's for a text-like block (the unit the fit divides by), else its box's."""
    box = ink or measured_box(folder)
    if box is None:
        return 0
    y0, y1, x0, x1 = rect
    rows = max(0, min(box[1] + box[3], y1 + 1) - max(box[1], y0))
    cols = max(0, min(box[0] + box[2], x1 + 1) - max(box[0], x0))
    return rows * cols


def pass_counts(y0, y1, x0, x1, parts, box):
    """(passes, touch) per frame of a rect run (rows y0..y1, columns x0..x1, inclusive; parts column regions, 0: one full-width
    pass per strip): the meter's walk (v2meter::detail::passes) of the strips the slice covers, 16 rows, 0-aligned, rounded out
    over the rows. Region i is columns [x0 + w*i/parts, x0 + w*(i+1)/parts) (Runner::invalidateRect); a rect as wide as the panel
    is one region (rows mode). touch = passes whose rect overlaps box (x, y, w, h; half-open); box None: 0."""
    top, bot = (y0 // STRIP) * STRIP, min(PANEL_H, -(-(y1 + 1) // STRIP) * STRIP)
    w = x1 - x0 + 1
    if parts <= 0 or w >= PANEL_W:
        regions = [(max(0, x0), min(PANEL_W, x1 + 1))]
    else:
        regions = [(x0 + w * i // parts, x0 + w * (i + 1) // parts) for i in range(parts)]
    passes = touch = 0
    for sy in range(top, bot, STRIP):
        for lo, hi in regions:
            lo, hi = max(0, lo), min(PANEL_W, hi)
            if hi <= lo:
                continue
            passes += 1
            if box and box[0] < hi and box[0] + box[2] > lo and box[1] < sy + STRIP and box[1] + box[3] > sy:
                touch += 1
    return passes, touch


def annotate(rows, themes):
    """The CSV rows (dicts of the old columns) with parts, passes and touch added, from each cal theme's band and block box
    (parts 0). Rows of other themes get zeros. SystemExit when a band row's rows are not the theme's band_for rows."""
    themes = Path(themes)
    out, cache = [], {}
    for r in rows:
        name = r["theme"]
        if name.startswith("cal-") and (themes / name).is_dir():
            if name not in cache:
                f = themes / name
                cache[name] = (band_for(f, ink_rect(f)), measured_box(f))
            (b0, b1, brows, _), box = cache[name]
            nrows = int(r["band"] or 0)
            if nrows and nrows != brows:
                raise SystemExit("%s: a band row of %d rows, but this theme's band is %d rows (other --themes?)" % (name, nrows, brows))
            p, t = pass_counts(b0, b1, 0, PANEL_W - 1, 0, box) if nrows else pass_counts(0, PANEL_H - 1, 0, PANEL_W - 1, 0, box)
        else:
            p = t = 0
        out.append(dict(r, parts=0, passes=p, touch=t))
    return out


def record(out, theme, run, frames, expect_screen, redraw, loaded=(True, ""), band=None, parts=0, counts=(0, 0), cols=PANEL_W, live=False):
    """(out + the run's rows when it is good, [message for a skipped run]). A bad run is never recorded. `loaded` is
    theme_loaded()'s answer: the positive proof that the board ran this theme (the screen alone cannot show it: the
    built-in theme also starts on Scan)."""
    max_px = None
    if band and parts > 0:      # a rect run draws its strip-rounded rows x its columns; 1.2x allows for slack, full-width rows are far above
        rows = min(PANEL_H, -(-(band[1] + 1) // STRIP) * STRIP) - (band[0] // STRIP) * STRIP
        max_px = int(1.2 * rows * cols)
    ok, why = judge(frames, expect_screen, redraw, int(MIN_COVER * band[2] * cols) if band else None, max_px)
    if ok and not loaded[0]:
        ok, why = False, loaded[1]
    if not ok:
        return out, ["%s run %d: skipped: %s" % (theme, run, why)]
    return out + csv_rows(theme, run, frames, (band[2], band[3]) if band else None, parts, counts, live), []


def router_screens(router_h=None):
    """{"scan": 0, "domain": 1, ...}: ui/router.h's `enum class Screen`, the firmware's screen numbers (FrameLog's s)."""
    text = (router_h or ROOT / "ui" / "router.h").read_text()
    m = re.search(r"enum class Screen\s*:\s*int\s*\{([^}]*)\}", text)
    if not m:
        raise SystemExit("ui/router.h: no enum class Screen")
    return {n.strip().lower(): i for i, n in enumerate(m.group(1).split(","))}


def expected_screen(folder):
    """The firmware screen number of a theme folder's start screen (its engine), the `s` its frames must show."""
    folder = Path(folder)
    start = json.loads((folder / "theme.json").read_text())["start"]
    engine = json.loads((folder / "screens" / (start + ".json")).read_text()).get("engine")
    nums = router_screens()
    if engine not in nums:
        raise SystemExit("%s: start screen %r is not an engine screen: no expected screen number" % (folder, start))
    return nums[engine]


def summarise(by_theme, base="builtin"):
    """{theme: (mean compose us, percent of the base theme's mean)}."""
    means = {k: sum(f["compose_us"] for f in v) / len(v) for k, v in by_theme.items() if v}
    b = means.get(base)
    return {k: (m, 100.0 * m / b if b else float("nan")) for k, m in means.items()}


# --- the serial parts: thin ---
def _sdput():
    spec = importlib.util.spec_from_file_location("sdput", Path(__file__).resolve().parent / "sdput.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def reopen(sd, port, old):
    old.close()
    time.sleep(10.0)                 # the reboot and its banner
    link = sd.Link(port)
    if not link.wait_ready(timeout=90.0):
        raise SystemExit("the board did not come back after the reboot")
    return link


def command(link, line, prefix, timeout=8.0, tries=2):
    """Send a switch command and wait for its reply. The board is busiest just after a reboot (theme load, first full
    composes, boot log) and can miss the first one: wait up to `timeout` s, resend once, then give up (False)."""
    for _ in range(tries):
        link.send(line)
        for r in link.lines(timeout):
            if r.startswith(prefix):
                return True
    return False


def collect(link, seconds):
    return parse_fv2("".join(l + "\n" for l in link.lines(seconds)))


def select(sd, link, folder):
    """/themes/v2.txt: the installed folder, or None for the built-in theme."""
    if folder is None:
        link.send("SDDEL /themes/v2.txt")
        return link.expect("OK", 5.0) in ("OK", "ERR no such file")
    return sd.put_all(link, [sd.select_file(folder)])


def remove(sd, link, folder, files):
    """Delete the installed files, then the folder's subdirs and the folder. SDRMDIR takes "<folder>" or "<folder>/<sub>"
    (device/sdcmd.h rmdirPolicy), NOT a /themes/ path. Any reply but OK is reported, never ignored."""
    def ask(line):
        link.send(line)
        r = link.expect("OK", 5.0)
        if r != "OK":
            print("cleanup warning: %s -> %s" % (line, r or "no reply"), file=sys.stderr)
    for path, _ in files:
        ask("SDDEL " + path)
    subs = sorted({p.split("/")[3] for p, _ in files if p.count("/") >= 4})     # /themes/<folder>/<sub>/<file>
    for sub in subs:
        ask("SDRMDIR %s/%s" % (folder, sub))
    ask("SDRMDIR " + folder)


class Session:
    """The open console, kept where cleanup can reach it even when a step raises mid-run (reopen replaces it)."""
    def __init__(self, link):
        self.link = link


def cleanup(sd, port, sess, folder, files, state):
    """Best effort, every exit path: switches off, selection removed, folder deleted. Never raises (the caller's own
    error must survive). Order: V2REDRAW 0, V2SWEEP 1, FRAMELOG 0, select -, delete."""
    def attempt(fn):
        try:
            fn()
        except Exception as e:          # keep cleaning; a second Ctrl-C (KeyboardInterrupt) is not caught: it aborts the cleanup
            print("cleanup: %s" % e, file=sys.stderr)
    if state.get("dead"):
        def reconnect():
            sess.link = sd.Link(port)
            sess.link.wait_ready(timeout=90.0)
        attempt(reconnect)
    link = sess.link
    if state.get("redraw"):
        attempt(lambda: command(link, "V2REDRAW 0", "v2redraw: off"))
    if state.get("sweep"):
        attempt(lambda: command(link, "V2SWEEP 1", "v2sweep: on"))
    if state.get("framelog"):
        attempt(lambda: command(link, "FRAMELOG 0", "framelog: off"))
    if state.get("installed") or state.get("selected"):
        attempt(lambda: select(sd, link, None))
    if folder is not None and state.get("installed"):
        attempt(lambda: remove(sd, link, folder, files))


def measure(sd, port, sess, folder_path, seconds, redraw, band=None, parts=None):
    """Install (folder_path None: the built-in theme), select, reboot and time one run. band: None (full repaints,
    "V2REDRAW 1"), (y0, y1): "V2REDRAW 1 y0 y1", rows y0..y1 inclusive, or (y0, y1, x0, x1): that rect, columns inclusive, as `parts` equal column regions ("... x1 n"; None: the board's default of one,
    echoed all the same as "... x1 1"). Returns (frames, diag text, folder).
    On any exit, error included, the cleanup runs."""
    folder, files = (None, [])
    state = {}
    try:
        if folder_path is not None:
            folder, files = sd.pack_files(str(folder_path))
            state["installed"] = True          # set before the upload: a half-written folder is deleted too
            if not sd.put_all(sess.link, files):
                raise SystemExit("could not install %s" % folder_path)
        state["selected"] = True
        if not select(sd, sess.link, folder):
            raise SystemExit("could not write /themes/v2.txt")
        sess.link.send("REBOOT")
        state["dead"] = True                   # until the port is back
        sess.link = reopen(sd, port, sess.link)
        state["dead"] = False
        if not command(sess.link, "FRAMELOG 1", "framelog: on"):
            raise SystemExit("FRAMELOG did not turn on: is this the v2 runner build (ws-c5-35-v2)?")
        state["framelog"] = True
        for cmd, prefix in (("OMENSDEMO", "omensdemo:"), ("MESHDEMO", "meshdemo:")):    # the spec's bench rows, every run
            if not command(sess.link, cmd, prefix, tries=1):      # additive: a resend after a late reply would add its rows again
                raise SystemExit("%s got no reply: is this the v2 runner build (ws-c5-35-v2)?" % cmd)
        if parts is not None and Path(str(folder_path)).name == "cal-radar":    # the Scan sweep repaints its wedge every frame: freeze it, or the rect pair is not the same pixels
            state["sweep"] = True              # set first: a half-applied command is switched back on
            if not command(sess.link, "V2SWEEP 0", "v2sweep: off", tries=1):
                raise SystemExit("V2SWEEP got no reply: flash the v2 runner build with the sweep switch")
        if redraw:
            state["redraw"] = True             # set first: a half-applied command is switched off again
            args = "" if not band else " " + " ".join("%d" % v for v in band)    # (y0, y1) rows, or (y0, y1, x0, x1) a rect
            cmd = "V2REDRAW 1" + args + ("" if parts is None else " %d" % parts)
            echo = "v2redraw: on" + args + (" %d" % (1 if parts is None else parts) if band and len(band) == 4 else "")     # older firmware replies a bare "on" and repaints everything
            if not command(sess.link, cmd, echo):
                raise SystemExit("V2REDRAW did not turn on%s: is this the v2 runner build (ws-c5-35-v2)?" % ("" if not band else " at that band (no echo of it)"))
        for _ in sess.link.lines(2.0):        # settle: the theme switch's first repaints
            pass
        frames = collect(sess.link, seconds)
        return frames, diag(sess.link), folder
    finally:
        cleanup(sd, port, sess, folder, files, state)


def diag_timeout(baud=115200):
    """Seconds to wait for a full DIAG dump: the log rotates at 128 KiB (device/elog.cpp CAP), 10 bits a byte on the wire,
    1.5x for the board's own pace plus 2 s: 1.5 * 131072 * 10 / 115200 + 2 = 19.1 s at 115200."""
    return 1.5 * 131072 * 10 / baud + 2.0


def diag(link):
    """The board's event log (DIAG): the proof of what this boot loaded. None when the END marker did not arrive."""
    link.send("DIAG")
    text, inside, done = [], False, False
    for line in link.lines(diag_timeout(getattr(getattr(link, "s", None), "baudrate", 115200) or 115200)):
        if line.startswith("=== DIAG END"):
            done = True
            break
        if line.startswith("=== DIAG BEGIN"):
            inside = True
        elif inside:
            text.append(line)
    return "\n".join(text) if done else None


def save(path, rows):
    """Written after every run, so a failure later keeps what was measured."""
    with open(path, "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(CSV_HEAD)
        w.writerows(rows)


def load_csv(path):
    with open(path, newline="") as fh:
        rows = list(csv.DictReader(fh))
    for r in rows:
        r["live"] = int(r.get("live") or 0)       # an older CSV has no live column
    return rows


def annotate_main(a):
    """--annotate IN --themes DIR --out OUT: add parts, passes, touch to an older CSV (no board)."""
    rows = annotate(load_csv(a.annotate), a.themes)
    with open(a.out, "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(CSV_HEAD)
        w.writerows([[r["theme"], r["run"], r["screen"], r["drawn"], r["compose_us"], r.get("band") or 0, r.get("ovl") or 0,
                      r["parts"], r["passes"], r["touch"], r.get("live", 0)] for r in rows])
    print("annotated %d rows to %s" % (len(rows), Path(a.out).resolve()))
    return 0


def live_plan(folders):
    """Live runs (no V2REDRAW) of any theme folders: the built-in theme (no folder) first, then each folder under its folder name."""
    plan = [("builtin", None, expected_screen(ROOT / "ui" / "v2" / "builtin"), None, None, 0, (0, 0))]
    return plan + [(Path(f).name, Path(f), expected_screen(f), None, None, 0, (0, 0)) for f in folders]


def plan_for(a, runs):
    """(plan, runs, redraw, live) for --validate (builtin, example, standin), --live (live_plan), else the cal runs. `runs` is
    --runs, or None for the default of the mode (3; --live 2; --validate 1)."""
    if a.live:
        return live_plan(a.live), runs or 2, False, True
    if a.validate:
        themes = Path(a.themes)
        plan = [("builtin", None, expected_screen(ROOT / "ui" / "v2" / "builtin")),
                ("example", Path(a.example), expected_screen(a.example)),
                ("standin", themes / "standin", expected_screen(themes / "standin"))]
        return [p + (None, None, 0, (0, 0)) for p in plan], runs or 1, False, True
    return None, runs or 3, True, False


def cal_plan(themes, name, expect, rect_only):
    """The runs of one cal theme: (name, path, expect, band, rect, parts, counts); band = band_for's tuple or None, rect =
    (y0, y1, x0, x1) or None. Full, band, then the rect at parts 1 and 8 (rect_only: only those)."""
    path = themes / name
    ink = ink_rect(path)
    band, rect, box = band_for(path, ink), rect_for(path, ink), measured_box(path)
    plan = []
    if not rect_only:
        plan.append((name, path, expect, None, None, 0, pass_counts(0, PANEL_H - 1, 0, PANEL_W - 1, 0, box)))
        plan.append((name, path, expect, band, None, 0, pass_counts(band[0], band[1], 0, PANEL_W - 1, 0, box)))
    rb = (rect[1] - rect[0] + 1, rect_ovl(path, rect, ink))
    for parts in (1, 8):
        plan.append((name, path, expect, (rect[0], rect[1]) + rb, rect, parts, pass_counts(*rect, parts, box)))
    return plan


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port")
    ap.add_argument("--themes", help="folder written by tools/v2calib.py (not needed with --live)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--annotate", metavar="IN.csv", help="add the parts, passes and touch columns to an older CSV (no board; needs --themes, --out)")
    ap.add_argument("--rect-only", action="store_true", help="time only the rect pairs (parts 1 and 8) of the cal themes")
    ap.add_argument("--runs", type=int, default=None, help="default 3 (2 with --live, 1 with --validate)")
    ap.add_argument("--seconds", type=float, default=None, help="default 15 (60 with --validate or --live)")
    ap.add_argument("--validate", action="store_true")
    ap.add_argument("--live", nargs="+", metavar="FOLDER", help="time these theme folders live (no V2REDRAW) after the built-in theme; rows get live 1")
    ap.add_argument("--example", default=str(ROOT / "docs" / "v2" / "examples" / "blocks-demo"))
    ap.add_argument("--only", nargs="*", help="theme folder names to measure (default: all cal-* and standin)")
    a = ap.parse_args(argv)
    if a.annotate:
        return annotate_main(a)
    if not a.port:
        ap.error("--port is required (except with --annotate)")
    if not a.themes and not a.live:
        ap.error("--themes is required (except with --live or --annotate)")
    live_mode = a.validate or bool(a.live)
    seconds = a.seconds if a.seconds is not None else (60.0 if live_mode else 15.0)
    plan, runs, redraw, live = plan_for(a, a.runs)
    if plan is None:
        themes = Path(a.themes)
        names = a.only or sorted(p.name for p in themes.iterdir() if (p / "theme.json").is_file() and p.name != "standin")
        plan = []
        for n in names:
            e = expected_screen(themes / n)
            if n.startswith("cal-"):
                plan += cal_plan(themes, n, e, a.rect_only)       # full, band (the F / weight split), rect at 1 and 8 parts (the pass split)
            elif not a.rect_only:
                plan.append((n, themes / n, e, None, None, 0, (0, 0)))
    sd = _sdput()
    sess = Session(sd.Link(a.port))
    if not sess.link.wait_ready():
        sys.exit("the board did not answer on %s" % a.port)
    out, skipped, by_theme = [], [], {}
    try:
        for name, path, expect, band, rect, parts, counts in plan:
            tag = name + (" band %d-%d" % (band[0], band[1]) if band else "") + (" cols %d-%d x%d" % (rect[2], rect[3], parts) if rect else "")
            for run in range(1, runs + 1):
                try:
                    frames, log, folder = measure(sd, a.port, sess, path, seconds, redraw, rect if rect else band[:2] if band else None, parts if rect else None)
                except (SystemExit, OSError) as e:       # one failed run (cleanup has run) must not end the calibration
                    msg = "%s run %d: skipped: %s" % (tag, run, e)
                    skipped.append(msg)
                    print(msg)
                    continue
                loaded = theme_loaded(log, folder) if folder else (True, "")     # the built-in theme names no folder
                out, bad = record(out, name, run, frames, expect, redraw, loaded, band, parts, counts, rect[3] - rect[2] + 1 if rect else PANEL_W, live)
                skipped += bad
                by_theme.setdefault(name, [])
                if not bad:
                    by_theme[name] += frames
                print("%s run %d: %d frames%s" % (tag, run, len(frames), "  " + bad[0] if bad else ""))
                save(a.out, out)
        sess.link.send("REBOOT")              # leave the board on the built-in theme
    finally:
        sess.link.close()
    save(a.out, out)
    if live:
        for k, (m, pct) in summarise(by_theme).items():
            print("%-8s mean compose %8.0f us per frame  %6.1f%% of built-in" % (k, m, pct))
    for s in skipped:
        print("SKIPPED " + s, file=sys.stderr)
    print("wrote %d frames to %s" % (len(out), Path(a.out).resolve()))
    return 1 if skipped else 0


if __name__ == "__main__":
    sys.exit(main())
