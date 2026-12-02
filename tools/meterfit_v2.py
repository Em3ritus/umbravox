#!/usr/bin/env python3
"""Fit the v2 meter's block weights from board timings of the calibration themes
(docs/superpowers/specs/2026-12-01-v2-meter-calibration-design.md).

    python3 tools/v2calib.py THEMES
    ... tools/meterprobe_v2.py ... --themes THEMES --out cal.csv
    python3 tools/meterfit_v2.py cal.csv --areas THEMES --out ui/v2/meter_weights.inc

Per theme the median compose_us of each run, then the median of those run medians. The model is the meter's own, additive:
w_bg = us_empty / (W*H); w_t = (us_t - us_empty) / area_t, in ns per pixel, then scaled so text = 1000. The 44x44 tap-hook
group every theme carries is in cal-empty too, so it cancels; its area is not divided by (only blocks of the measured type
count; cal-group has no hook, its group is the measured one). Under V2REDRAW every frame is full-screen, so a per-frame
fixed cost cannot be told from w_bg: kWeightFrame is written as 0 (Task 8's validation decides if it is needed).

A type with no cal-<type> folder under --areas cannot be measured and gets the largest measured weight. Exit 2, nothing
written, when: fewer than 2 runs for a theme, a theme with no rows, run medians spreading over 10% of their median, a
negative weight, or no usable text weight.
"""
import argparse
import csv
import datetime
import statistics
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TYPES = ["text", "value", "picture", "button", "group", "count", "badge", "channel", "radar", "spectrum", "list", "para",
         "map", "chart", "touchpad"]
MAX_SPREAD = 0.10
MIN_RUNS = 2
MIN_COVER = 0.9      # a calibration frame must repaint at least this much of the panel (V2REDRAW)


class Refused(Exception):
    pass


def read_areas(themes):
    """{type: block area, 'bg': panel px} for every cal-<type> folder under themes (via sim/v2_areas, the strict loader)."""
    exe = ROOT / "sim" / "v2_areas"
    out = {}
    for t in TYPES:
        d = Path(themes) / ("cal-" + t)
        if not d.is_dir():
            continue
        try:
            r = subprocess.run([str(exe), str(d)], capture_output=True, text=True)
        except OSError as e:
            raise Refused("cannot run %s (make -C sim v2_areas): %s" % (exe, e))
        if r.returncode != 0:
            raise Refused("%s: v2_areas failed: %s" % (d.name, r.stderr.strip()))
        area = 0
        for line in r.stdout.splitlines():
            p = line.split()
            if len(p) == 4 and p[0] == "type" and p[1] == t:
                area += int(p[3])
            elif p[:1] == ["bg"]:
                out["bg"] = int(p[1])
        if "bg" not in out:
            raise Refused("%s: v2_areas printed no bg line" % d.name)
        if area <= 0:
            raise Refused("%s: no block of type %s has an area" % (d.name, t))
        out[t] = area
    return out


def run_medians(rows, theme, min_drawn=0):
    runs = {}
    for r in rows:
        if r["theme"] == theme:
            runs.setdefault(r["run"], [])
            if r["drawn"] >= min_drawn:
                runs[r["run"]].append(r["compose_us"])
    if any(not v for v in runs.values()):
        raise Refused("%s: a run has no full-screen frames (drawn >= %d px)" % (theme, min_drawn))
    if not runs:
        raise Refused("%s: no rows" % theme)
    if len(runs) < MIN_RUNS:
        raise Refused("%s: %d run(s), needs at least %d" % (theme, len(runs), MIN_RUNS))
    med = [statistics.median(v) for v in runs.values()]
    m = statistics.median(med)
    if m <= 0 or (max(med) - min(med)) > MAX_SPREAD * m:
        raise Refused("%s: run medians %s spread over %d%% of their median" % (theme, med, MAX_SPREAD * 100))
    return m


def fit(rows, areas):
    """(weights[16], bg, notes) from CSV rows and {type: area, 'bg': px}; raises Refused. notes: floored, filled, big."""
    if "bg" not in areas:
        raise Refused("no bg area (no cal-<type> folder under --areas)")
    bgpx = areas["bg"]
    md = int(MIN_COVER * bgpx)
    empty = run_medians(rows, "cal-empty", md)
    ns = {}
    for t in TYPES:
        if t not in areas:
            continue                                    # unmeasurable: the largest, below
        ns[t] = (run_medians(rows, "cal-" + t, md) - empty) * 1000.0 / areas[t]
        if ns[t] < 0:
            raise Refused("%s: negative weight (%.3f ns/px)" % (t, ns[t]))
    if ns.get("text", 0) <= 0:
        raise Refused("no usable text weight")
    k = 1000.0 / ns["text"]
    floored = [(t, v) for t, v in ns.items() if round(v * k) < 1]
    w = {t: min(65535, max(1, round(v * k))) for t, v in ns.items()}
    big = max(w.values())
    wbg = min(65535, max(1, round(empty * 1000.0 / bgpx * k)))
    filled = [t for t in TYPES if t not in w]
    return [0] + [w.get(t, big) for t in TYPES], wbg, {"floored": floored, "filled": filled, "big": big}


def render(w, wbg, today, notes=None):
    notes = notes or {"floored": [], "filled": [], "big": 0}
    extra = ""
    if notes["floored"]:
        extra += "// floored to 1: %s\n" % ", ".join(t for t, _ in notes["floored"])
    if notes["filled"]:
        extra += "// not measured, set to max %d: %s\n" % (notes["big"], ", ".join(notes["filled"]))
    return ("// ui/v2/meter_weights.inc -- GENERATED by tools/meterfit_v2.py: measured on the Waveshare, %s, tools/meterfit_v2.py.\n"
            "// ns per block pixel, a text block = 1000. A type that could not be measured has the largest.\n"
            "%s"
            "constexpr uint16_t kWeight[B_TOUCHPAD + 1] = {%s};\n"
            "constexpr uint16_t kWeightBg = %d;\n"
            "constexpr uint16_t kWeightFrame = 0;   // per frame that composed anything; 0 until validation shows partial frames need it\n"
            % (today, extra, ", ".join(str(x) for x in w), wbg))


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv")
    ap.add_argument("--areas", required=True, help="the themes folder v2calib.py wrote")
    ap.add_argument("--out", required=True)
    a = ap.parse_args(argv)
    try:
        with open(a.csv, newline="") as fh:
            rows = [{"theme": r["theme"], "run": r["run"], "drawn": int(r["drawn"]), "compose_us": int(r["compose_us"])}
                    for r in csv.DictReader(fh)]
        areas = read_areas(a.areas)
        dropped = sum(1 for r in rows if r["theme"].startswith("cal-") and r["drawn"] < MIN_COVER * areas.get("bg", 0))
        w, wbg, notes = fit(rows, areas)
    except (Refused, OSError, KeyError, TypeError, ValueError) as e:
        print("refused: %s" % e, file=sys.stderr)
        return 2
    text = render(w, wbg, datetime.date.today().isoformat(), notes)
    print("dropped %d partial-frame row(s) (drawn < %d%% of the panel)" % (dropped, MIN_COVER * 100))
    for t, v in notes["floored"]:
        print("floored to 1: %s (raw %.4f ns/px)" % (t, v))
    if notes["filled"]:
        print("not measured, set to max %d: %s" % (notes["big"], ", ".join(notes["filled"])))
    tmp = Path(a.out).with_name(Path(a.out).name + ".tmp")
    tmp.write_text(text)
    tmp.replace(a.out)
    print("wrote %s" % a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
