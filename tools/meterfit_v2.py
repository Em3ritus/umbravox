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
fixed cost cannot be told from w_bg; the probe therefore also times every theme at one band of rows (V2REDRAW 1 y0 y1; CSV
columns band = rows of the band, 0 for a full-screen row, and ovl = the block's pixels inside the band). cost = F + bg*px +
w*block px: the empty theme's two sizes give bg and F; kWeightFrame = F in the meter's units (us * k, k = 1000 / text ns).
A type's weight is still (full - empty) / area (F cancels). Each type's own intercept, from its two sizes, is reported; one
that differs from F by over 1 ms is a per-block fixed cost the model does not have (listed in the notes and the .inc, not
hidden). A CSV without band rows (an older one) fits with F = 0 and says so.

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


def run_medians(rows, theme, min_drawn=0, band=0, stats=None):
    """Median of the run medians of a theme's rows of one kind (band 0: full screen; else that band's rows). stats, if given,
    gets the median drawn px and ovl of the kept rows."""
    runs, drawn, ovl = {}, [], []
    for r in rows:
        if r["theme"] == theme and r["band"] == band:
            runs.setdefault(r["run"], [])
            if r["drawn"] >= min_drawn:
                runs[r["run"]].append(r["compose_us"])
                drawn.append(r["drawn"])
                ovl.append(r["ovl"])
    if stats is not None and drawn:
        stats["drawn"], stats["ovl"] = statistics.median(drawn), statistics.median(ovl)
    if any(not v for v in runs.values()):
        raise Refused("%s: a run has no %s frames (drawn >= %d px)" % (theme, "band" if band else "full-screen", min_drawn))
    if not runs:
        raise Refused("%s: no rows" % theme)
    if len(runs) < MIN_RUNS:
        raise Refused("%s: %d run(s), needs at least %d" % (theme, len(runs), MIN_RUNS))
    med = [statistics.median(v) for v in runs.values()]
    m = statistics.median(med)
    if m <= 0 or (max(med) - min(med)) > MAX_SPREAD * m:
        raise Refused("%s: run medians %s spread over %d%% of their median" % (theme, med, MAX_SPREAD * 100))
    return m


def has_band(rows, theme):
    return any(r["theme"] == theme and r["band"] > 0 for r in rows)


def fit(rows, areas):
    """(weights[16], bg, notes, frame) from CSV rows and {type: area, 'bg': px}; raises Refused.
    notes: floored, filled, big, F_us, nof (no band rows), intercepts [(type, us)], skipped [type] (no intercept check), clamped (F < 0), odd [(type, us)] (differ from F by > 1 ms)."""
    if "bg" not in areas:
        raise Refused("no bg area (no cal-<type> folder under --areas)")
    bgpx = areas["bg"]
    md = int(MIN_COVER * bgpx)
    empty = run_medians(rows, "cal-empty", md)
    F, bg_us, nof, intercepts, odd, skipped, clamped = 0.0, None, True, [], [], [], False
    if has_band(rows, "cal-empty"):
        brows = max(r["band"] for r in rows if r["theme"] == "cal-empty")
        st = {}
        eb = run_medians(rows, "cal-empty", int(MIN_COVER * brows * 480), brows, st)
        if bgpx - st["drawn"] <= 0:
            raise Refused("cal-empty band rows are full-size (%d px drawn, panel %d): the board repainted everything for a band "
                          "command (firmware without V2REDRAW band support?)" % (st["drawn"], bgpx))
        bg_us = (empty - eb) / (bgpx - st["drawn"])
        if bg_us <= 0:
            raise Refused("cal-empty: the band frames (%.0f us) are not faster than the full ones (%.0f us): no usable F / bg split"
                          % (eb, empty))
        nof = False
        F = empty - bg_us * bgpx
        if F < 0:
            F, clamped = 0.0, True
    ns = {}
    for t in TYPES:
        if t not in areas:
            continue                                    # unmeasurable: the largest, below
        full = run_medians(rows, "cal-" + t, md)
        ns[t] = (full - empty) * 1000.0 / areas[t]
        if not nof and not has_band(rows, "cal-" + t):
            skipped.append(t)
        if not nof and has_band(rows, "cal-" + t):
            brows = max(r["band"] for r in rows if r["theme"] == "cal-" + t)
            st = {}
            bnd = run_medians(rows, "cal-" + t, int(MIN_COVER * brows * 480), brows, st)
            if areas[t] <= st["ovl"]:
                skipped.append(t)
            if areas[t] > st["ovl"]:                   # two sizes of the block: a own intercept can be told from the weight
                yf, yb = full - bg_us * bgpx, bnd - bg_us * st["drawn"]
                w2 = (yf - yb) / (areas[t] - st["ovl"])
                a = yf - w2 * areas[t]
                intercepts.append((t, a))
                if abs(a - F) > 1000:
                    odd.append((t, a))
        if ns[t] < 0:
            raise Refused("%s: negative weight (%.3f ns/px)" % (t, ns[t]))
    if ns.get("text", 0) <= 0:
        raise Refused("no usable text weight")
    k = 1000.0 / ns["text"]
    floored = [(t, v) for t, v in ns.items() if round(v * k) < 1]
    w = {t: min(65535, max(1, round(v * k))) for t, v in ns.items()}
    big = max(w.values())
    wbg = min(65535, max(1, round((empty - F) * 1000.0 / bgpx * k)))
    frame = min(65535, max(0, round(F * k)))
    filled = [t for t in TYPES if t not in w]
    return ([0] + [w.get(t, big) for t in TYPES], wbg, frame,
            {"floored": floored, "filled": filled, "big": big, "F_us": F, "nof": nof, "intercepts": intercepts, "odd": odd,
             "skipped": skipped, "clamped": clamped})


def render(w, wbg, today, notes=None, frame=0, wpass=0, kpass=None):
    notes = notes or {"floored": [], "filled": [], "big": 0}
    extra = ""
    if notes.get("odd"):
        extra += "// per-block fixed cost the model lacks: %s\n" % ", ".join("%s (%+.0f us vs F)" % (t, a - notes["F_us"]) for t, a in notes["odd"])
    if notes["floored"]:
        extra += "// floored to 1: %s\n" % ", ".join("%s (raw %.4f ns/px)" % (t, v) for t, v in notes["floored"])
    if notes["filled"]:
        extra += "// not measured, set to max %d: %s\n" % (notes["big"], ", ".join(notes["filled"]))
    return ("// ui/v2/meter_weights.inc -- GENERATED by tools/meterfit_v2.py: measured on the Waveshare, %s, tools/meterfit_v2.py.\n"
            "// ns per block pixel, a text block = 1000. A type that could not be measured has the largest.\n"
            "%s"
            "constexpr uint16_t kWeight[B_TOUCHPAD + 1] = {%s};\n"
            "constexpr uint16_t kWeightBg = %d;\n"
            "constexpr uint16_t kWeightFrame = %d;   // per frame that composed anything: the fixed cost F (band frames); 0 when not measured\n"
            "constexpr uint32_t kWeightPass = %d;   // per compose call (one per strip or region the slice makes): meter units; 0 until fitted\n"
            "constexpr uint32_t kPass[B_TOUCHPAD + 1] = {%s};   // per block per compose call that touches its box: meter units; 0 until fitted\n"
            % (today, extra, ", ".join(str(x) for x in w), wbg, frame, wpass, ", ".join(str(x) for x in kpass) if kpass else "0"))


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv")
    ap.add_argument("--areas", required=True, help="the themes folder v2calib.py wrote")
    ap.add_argument("--out", required=True)
    a = ap.parse_args(argv)
    try:
        with open(a.csv, newline="") as fh:
            rows = [{"theme": r["theme"], "run": r["run"], "drawn": int(r["drawn"]), "compose_us": int(r["compose_us"]),
                     "band": int(r.get("band") or 0), "ovl": int(r.get("ovl") or 0)}
                    for r in csv.DictReader(fh)]
        areas = read_areas(a.areas)
        dropped = sum(1 for r in rows if r["theme"].startswith("cal-") and r["band"] == 0 and r["drawn"] < MIN_COVER * areas.get("bg", 0))
        w, wbg, frame, notes = fit(rows, areas)
    except (Refused, OSError, KeyError, IndexError, TypeError, ValueError, csv.Error) as e:
        print("refused: %s" % e, file=sys.stderr)
        return 2
    text = render(w, wbg, datetime.date.today().isoformat(), notes, frame)
    print("dropped %d partial-frame row(s) (drawn < %d%% of the panel)" % (dropped, MIN_COVER * 100))
    if notes["nof"]:
        print("no band rows: F = 0 (kWeightFrame 0; time the themes with the probe's band runs to measure it)")
    else:
        print("F = %.0f us per frame (kWeightFrame %d)" % (notes["F_us"], frame))
        if notes["clamped"]:
            print("F came out negative: clamped to 0 (kWeightFrame 0)")
        for t in notes["skipped"]:
            print("%s: intercept skipped (block not larger than its band overlap)" % t)
        for t, ic in notes["intercepts"]:
            print("%s: intercept %.0f us%s" % (t, ic, " differs from F by %+.0f us: a per-block fixed cost the model does not have" % (ic - notes["F_us"]) if (t, ic) in notes["odd"] else ""))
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
