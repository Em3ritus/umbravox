#!/usr/bin/env python3
"""Time the v2 calibration themes on a board (docs/superpowers/specs/2026-12-01-v2-meter-calibration-design.md).

    python3 tools/v2calib.py OUT
    ~/.platformio/penv/bin/python tools/meterprobe_v2.py --port /dev/ttyACM0 --themes OUT --runs 3 --seconds 15 --out cal.csv
    ~/.platformio/penv/bin/python tools/meterprobe_v2.py --port /dev/ttyACM0 --themes OUT --validate --out val.csv

Needs the v2 runner build on the Waveshare (env ws-c5-35-v2): FRAMELOG prints "[fv2] s <screen> d <drawn> c <compose us>"
for every v2-owned frame and V2REDRAW makes every frame a full repaint. Per theme and run the probe installs the folder
(tools/sdput.py's protocol), selects it (/themes/v2.txt), reboots, turns FRAMELOG on, sends OMENSDEMO and MESHDEMO (the bench rows every list screen shows; RAM only, gone at the next reboot) and turns V2REDRAW on, drops 2 s, collects
--seconds of [fv2] rows, turns both off, selects the built-in theme again and deletes the folder. Rows go to --out:

    theme,run,screen,drawn,compose_us,band,ovl

band is 0 for a full-screen row, else the rows of the band the run repainted (V2REDRAW 1 y0 y1: full width, y0..y1 inclusive);
ovl is the calibrated block's pixels inside that band (0 for a full row and for cal-empty). Every cal theme is timed twice,
full screen and at one band through the middle of its block (band_for: a quarter of the screen high, or half the block's
height when the block is shorter than that, so the block still has rows outside it): the fit (tools/meterfit_v2.py)
needs both to tell the per-frame cost F from the per-pixel weights. A CSV without the two columns is a full-only one.

A run is KEPT only when the board really ran that theme: the console's DIAG event log shows this boot logged
`v2: <folder>: loaded "<name>"` (device/v2dev.cpp; the screen number alone cannot tell, the built-in theme also starts
on Scan); and every frame's screen is the theme's start screen (an
uinav::Screen number, read from the theme folder and ui/router.h) and, under V2REDRAW, the frames cover at least 90% of
the 480x320 panel. Otherwise the board refused the theme and fell back to the built-in one: the run is reported and
SKIPPED, never recorded under the theme's name, and the exit code is 1.

--validate: no V2REDRAW, --seconds 60 unless given, themes = built-in (selection removed), example (docs/v2/examples/
blocks-demo) and standin (from --themes); prints the mean compose time per frame and the percentage of the built-in's.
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


def judge(frames, expect_screen, redraw, min_px=None):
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


def csv_rows(theme, run, frames, band=None):
    """band: None (a full-screen run) or (rows of the band, the block's pixels inside it)."""
    b = list(band) if band else [0, 0]
    return [[theme, run, f["screen"], f["drawn"], f["compose_us"]] + b for f in frames]


PANEL_W, PANEL_H = 480, 320
BAND_ROWS = 80          # a quarter of the panel's height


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
    return parse_ink(r.stdout, Path(folder).name[4:])


def band_for(folder, ink=None):
    """(y0, y1 inclusive, rows, block px inside the band) for a cal theme: the band runs through the middle of the calibrated
    block (the first block of the type named by the folder, cal-<type>; cal-empty: the middle of the panel, no block).
    80 rows, or half the block's height when it is shorter (then the block still has rows outside the band: two sizes of it).
    ink: the (x, y, w, h) the meter charges for a text, value or button block (ink_rect); the overlap is then the ink's, so
    it is in the same unit as the area the fit divides by (and so is the band: through the middle of the ink, half its height)."""
    folder = Path(folder)
    typ = folder.name[4:]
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


def record(out, theme, run, frames, expect_screen, redraw, loaded=(True, ""), band=None):
    """(out + the run's rows when it is good, [message for a skipped run]). A bad run is never recorded. `loaded` is
    theme_loaded()'s answer: the positive proof that the board ran this theme (the screen alone cannot show it: the
    built-in theme also starts on Scan)."""
    ok, why = judge(frames, expect_screen, redraw, int(MIN_COVER * band[2] * PANEL_W) if band else None)
    if ok and not loaded[0]:
        ok, why = False, loaded[1]
    if not ok:
        return out, ["%s run %d: skipped: %s" % (theme, run, why)]
    return out + csv_rows(theme, run, frames, (band[2], band[3]) if band else None), []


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
    error must survive). Order: V2REDRAW 0, FRAMELOG 0, select -, delete."""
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
    if state.get("framelog"):
        attempt(lambda: command(link, "FRAMELOG 0", "framelog: off"))
    if state.get("installed") or state.get("selected"):
        attempt(lambda: select(sd, link, None))
    if folder is not None and state.get("installed"):
        attempt(lambda: remove(sd, link, folder, files))


def measure(sd, port, sess, folder_path, seconds, redraw, band=None):
    """Install (folder_path None: the built-in theme), select, reboot and time one run. band: None (full repaints,
    "V2REDRAW 1"), (y0, y1): "V2REDRAW 1 y0 y1", rows y0..y1 inclusive, or (y0, y1, x0, x1): that rect, columns inclusive. Returns (frames, diag text, folder).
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
        if redraw:
            state["redraw"] = True             # set first: a half-applied command is switched off again
            args = "" if not band else " " + " ".join("%d" % v for v in band)    # (y0, y1) rows, or (y0, y1, x0, x1) a rect
            cmd, echo = "V2REDRAW 1" + args, "v2redraw: on" + args     # older firmware replies a bare "on" and repaints everything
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
        w.writerow(["theme", "run", "screen", "drawn", "compose_us", "band", "ovl"])
        w.writerows(rows)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port", required=True)
    ap.add_argument("--themes", required=True, help="folder written by tools/v2calib.py")
    ap.add_argument("--out", required=True)
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--seconds", type=float, default=None, help="default 15 (60 with --validate)")
    ap.add_argument("--validate", action="store_true")
    ap.add_argument("--example", default=str(ROOT / "docs" / "v2" / "examples" / "blocks-demo"))
    ap.add_argument("--only", nargs="*", help="theme folder names to measure (default: all cal-* and standin)")
    a = ap.parse_args(argv)
    seconds = a.seconds if a.seconds is not None else (60.0 if a.validate else 15.0)
    themes = Path(a.themes)
    if a.validate:
        plan = [("builtin", None, expected_screen(ROOT / "ui" / "v2" / "builtin")),
                ("example", Path(a.example), expected_screen(a.example)),
                ("standin", themes / "standin", expected_screen(themes / "standin"))]
        plan = [p + (None,) for p in plan]
        runs, redraw = 1, False
    else:
        names = a.only or sorted(p.name for p in themes.iterdir() if (p / "theme.json").is_file() and p.name != "standin")
        plan = []
        for n in names:
            e = expected_screen(themes / n)
            plan.append((n, themes / n, e, None))
            if n.startswith("cal-"):
                plan.append((n, themes / n, e, band_for(themes / n, ink_rect(themes / n))))      # the same theme at one band: the F / weight split
        runs, redraw = a.runs, True
    sd = _sdput()
    sess = Session(sd.Link(a.port))
    if not sess.link.wait_ready():
        sys.exit("the board did not answer on %s" % a.port)
    out, skipped, by_theme = [], [], {}
    try:
        for name, path, expect, band in plan:
            tag = name + (" band %d-%d" % (band[0], band[1]) if band else "")
            for run in range(1, runs + 1):
                try:
                    frames, log, folder = measure(sd, a.port, sess, path, seconds, redraw, band[:2] if band else None)
                except (SystemExit, OSError) as e:       # one failed run (cleanup has run) must not end the calibration
                    msg = "%s run %d: skipped: %s" % (tag, run, e)
                    skipped.append(msg)
                    print(msg)
                    continue
                loaded = theme_loaded(log, folder) if folder else (True, "")     # the built-in theme names no folder
                out, bad = record(out, name, run, frames, expect, redraw, loaded, band)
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
    if a.validate:
        for k, (m, pct) in summarise(by_theme).items():
            print("%-8s mean compose %8.0f us per frame  %6.1f%% of built-in" % (k, m, pct))
    for s in skipped:
        print("SKIPPED " + s, file=sys.stderr)
    print("wrote %d frames to %s" % (len(out), Path(a.out).resolve()))
    return 1 if skipped else 0


if __name__ == "__main__":
    sys.exit(main())
