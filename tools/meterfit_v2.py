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

Per-pass cost (the meter's pass term, docs/superpowers/plans/2026-12-02-meter-pass-cost.md): the CSV's parts, passes and touch
columns (parts 0 = full or band run; else the rect run's column regions; passes = compose calls per frame, touch = calls that
touch the measured block's box; meterprobe_v2.py writes them, --annotate adds them to an older CSV). Per theme the rect pair
(parts 1 and 8, same pixels) differs only by passes: P0 = (us8 - us1) / (passes8 - passes1) on cal-empty, and per type
P_T = ((us8 - us1) - P0 (passes8 - passes1)) / (touch8 - touch1). Every full/band row is first reduced by P0 * passes + P_T *
touch, then the fit above runs on the reduced times. kWeightPass = P0 and kPass[type] = P_T in the meter's units (us * k, as
kWeightFrame). A type without a rect pair gets P_T = 0 (its pass cost stays in its pixel weight) and is listed. Refused: P0 <= 0, a P_T below -10% of P0 (smaller negatives
clamp to 0 and are listed). A CSV with no rect rows writes kWeightPass 0 and kPass 0, saying "no pass rows".

A type with no cal-<type> folder under --areas cannot be measured and gets the largest measured weight. Exit 2, nothing
written, when: fewer than 2 runs for a theme, a theme with no rows, run medians spreading over 10% of their median, a
negative weight, or no usable text weight. --max-spread FRACTION (default 0.10) sets the run-median spread limit.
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


def cal_type(theme):
    """The block type a cal theme name measures: cal-<type> or cal-<type>-x2 (the scale-2 folder of that type) -> <type>."""
    name = theme[4:] if theme.startswith("cal-") else theme
    return name[:-3] if name.endswith("-x2") else name


def read_areas(themes):
    """{type: block area, 'bg': panel px} for every cal-<type> folder under themes (via sim/v2_areas, the strict loader);
    a cal-<type>-x2 folder is keyed '<type>-x2'."""
    exe = ROOT / "sim" / "v2_areas"
    out = {}
    for key in TYPES + [t + "-x2" for t in TYPES]:
        t = cal_type(key)
        d = Path(themes) / ("cal-" + key)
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
        out[key] = area
    return out


def run_medians(rows, theme, min_drawn=0, band=0, stats=None, parts=0, max_spread=MAX_SPREAD):
    """Median of the run medians of a theme's rows of one kind (band 0: full screen; else that band's rows; parts 0: full-width
    rows, else that rect run's). stats, if given, gets the median drawn px and ovl of the kept rows."""
    runs, drawn, ovl = {}, [], []
    for r in rows:
        if r["theme"] == theme and r["band"] == band and r["parts"] == parts:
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
    if m <= 0 or (max(med) - min(med)) > max_spread * m:
        raise Refused("%s: run medians %s spread over %d%% of their median (--max-spread FRACTION allows more, for content that varies between runs)" % (theme, med, round(max_spread * 100)))
    return m


def has_band(rows, theme):
    return any(r["theme"] == theme and r["band"] > 0 and r["parts"] == 0 for r in rows)


def rect_run(rows, theme, parts, max_spread=MAX_SPREAD):
    """(median us, passes, touch) of a theme's rect run at `parts` column regions, or None without rows. The rect run's rows are
    those with parts >= 1 (their band column is the rect's rows)."""
    sel = [r for r in rows if r["theme"] == theme and r["parts"] == parts]
    if not sel:
        return None
    rb = max(r["band"] for r in sel)
    us = run_medians(rows, theme, 0, rb, None, parts, max_spread)
    r0 = next(r for r in sel if r["band"] == rb)
    return us, r0["passes"], r0["touch"]


def pass_fit(rows, max_spread=MAX_SPREAD):
    """(P0, {type: P_T} in us, clamped [(type, us)]) from the rect pairs, or None when the CSV has no rect rows. P0 = (us8 - us1)
    / (passes8 - passes1) on cal-empty; P_T = ((us8 - us1) - P0 (passes8 - passes1)) / (touch8 - touch1)."""
    if not any(r["parts"] > 0 for r in rows):
        return None
    pair = {}
    for t in ["empty"] + TYPES:
        a, b = rect_run(rows, "cal-" + t, 1, max_spread), rect_run(rows, "cal-" + t, 8, max_spread)
        if a and b:
            pair[t] = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    if "empty" not in pair:
        raise Refused("rect rows but no cal-empty rect pair (parts 1 and 8): no per-pass cost")
    du, dp, _ = pair["empty"]
    if dp <= 0:
        raise Refused("cal-empty: the rect runs have no more passes at 8 parts than at 1 (passes column?)")
    p0 = du / dp
    if p0 <= 0:
        raise Refused("cal-empty: 8 column regions are not slower than 1 (%+.0f us): no usable per-pass cost" % du)
    pt, clamped = {}, []
    for t, (du, dp, dt) in pair.items():
        if t == "empty":
            continue
        if dt <= 0:
            raise Refused("cal-%s: the rect runs touch the block no more often at 8 parts than at 1 (touch column?)" % t)
        v = (du - p0 * dp) / dt
        if v < -0.10 * p0:
            raise Refused("cal-%s: per-block pass cost %.1f us is below -10%% of the pass cost (%.1f us): noise or a wrong count" % (t, v, p0))
        if v < 0:
            clamped.append((t, v))
            v = 0.0
        pt[t] = v
    return p0, pt, clamped


def fit(rows, areas, max_spread=MAX_SPREAD):
    """(weights[16], bg, frame, notes, wpass, kpass[16]) from CSV rows and {type: area, 'bg': px}; raises Refused.
    wpass, kpass: the per-pass costs in meter units (0 and all 0 when the CSV has no rect rows: notes["nopass"]).
    notes: x2 [type] (a measured scale-2 weight), wx2 (kWeightX2 list); P0_us, pt {type: us}, pclamped [(type, us)], pfilled [type], nopass; floored, filled, big, F_us, nof (no band rows), intercepts [(type, us)], skipped [type] (no intercept check), clamped (F < 0), odd [(type, us)] (differ from F by > 1 ms)."""
    if "bg" not in areas:
        raise Refused("no bg area (no cal-<type> folder under --areas)")
    bgpx = areas["bg"]
    md = int(MIN_COVER * bgpx)
    pf = pass_fit(rows, max_spread)
    P0, pt, pclamped, pfilled = 0.0, {}, [], []
    if pf:
        P0, pt, pclamped = pf
        pfilled = [t for t in TYPES if t not in pt]       # no usable rect pair: P_T 0, its pass cost stays in its pixel weight
        for r in rows:
            if r["parts"] == 0 and r["theme"].startswith("cal-") and r["passes"] <= 0:
                raise Refused("%s: full/band rows without a passes count (annotate the CSV: meterprobe_v2.py --annotate)" % r["theme"])
        rows = [dict(r, compose_us=r["compose_us"] - P0 * r["passes"] - pt.get(cal_type(r["theme"]), 0.0) * r["touch"])
                if r["parts"] == 0 and r["theme"].startswith("cal-") else r for r in rows]
    empty = run_medians(rows, "cal-empty", md, max_spread=max_spread)
    F, bg_us, nof, intercepts, odd, skipped, clamped = 0.0, None, True, [], [], [], False
    if has_band(rows, "cal-empty"):
        brows = max(r["band"] for r in rows if r["theme"] == "cal-empty" and r["parts"] == 0)
        st = {}
        eb = run_medians(rows, "cal-empty", int(MIN_COVER * brows * 480), brows, st, max_spread=max_spread)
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
    ns, ns2 = {}, {}
    for key in TYPES + [t + "-x2" for t in TYPES]:
        t = cal_type(key)
        if key not in areas:
            continue                                    # unmeasurable: the largest (a scale-2 weight: the scale-1 one), below
        if key != t and not any(r["theme"] == "cal-" + key for r in rows):
            continue                                    # a scale-2 folder that was not timed: kWeightX2 = kWeight for the type
        # a cal-<type>-x2 folder is fitted like the type's own (same reduction by the type's kPass); its rect pair is never read:
        # the type's kPass stays the scale-1 pair's
        full = run_medians(rows, "cal-" + key, md, max_spread=max_spread)
        v = (full - empty) * 1000.0 / areas[key]
        (ns2 if key != t else ns)[t] = v
        if not nof and not has_band(rows, "cal-" + key):
            skipped.append(key)
        if not nof and has_band(rows, "cal-" + key):
            brows = max(r["band"] for r in rows if r["theme"] == "cal-" + key and r["parts"] == 0)
            st = {}
            bnd = run_medians(rows, "cal-" + key, int(MIN_COVER * brows * 480), brows, st, max_spread=max_spread)
            if areas[key] <= st["ovl"]:
                skipped.append(key)
            if areas[key] > st["ovl"]:                   # two sizes of the block: a own intercept can be told from the weight
                yf, yb = full - bg_us * bgpx, bnd - bg_us * st["drawn"]
                w2 = (yf - yb) / (areas[key] - st["ovl"])
                a = yf - w2 * areas[key]
                intercepts.append((key, a))
                if abs(a - F) > 1000:
                    odd.append((key, a))
        if v < 0:
            raise Refused("%s: negative weight (%.3f ns/px)" % (key, v))
    if ns.get("text", 0) <= 0:
        raise Refused("no usable text weight")
    k = 1000.0 / ns["text"]
    floored = [(t, v) for t, v in ns.items() if round(v * k) < 1]
    w = {t: min(65535, max(1, round(v * k))) for t, v in ns.items()}
    big = max(w.values())
    wbg = min(65535, max(1, round((empty - F) * 1000.0 / bgpx * k)))
    frame = min(65535, max(0, round(F * k)))
    filled = [t for t in TYPES if t not in w]
    cap = lambda v: min(2 ** 32 - 1, max(0, round(v * k)))
    wpass, kpass = cap(P0), [0] + [cap(pt.get(t, 0.0)) for t in TYPES]
    w1 = [0] + [w.get(t, big) for t in TYPES]
    w2x = {t: min(65535, max(1, round(v * k))) for t, v in ns2.items()}
    return (w1, wbg, frame,
            {"nopass": pf is None, "P0_us": P0, "pt": pt, "pclamped": pclamped, "pfilled": pfilled, "floored": floored, "filled": filled, "big": big, "F_us": F, "nof": nof, "intercepts": intercepts, "odd": odd,
             "skipped": skipped, "clamped": clamped,
             "x2": [t for t in TYPES if t in w2x], "wx2": [0] + [w2x.get(t, w1[i]) for i, t in enumerate(TYPES, 1)]}, wpass, kpass)


def render(w, wbg, today, notes=None, frame=0, wpass=0, kpass=None, wx2=None):
    notes = notes or {"floored": [], "filled": [], "big": 0}
    extra = ""
    if notes.get("odd"):
        extra += "// per-block fixed cost the model lacks: %s\n" % ", ".join("%s (%+.0f us vs F)" % (t, a - notes["F_us"]) for t, a in notes["odd"])
    if notes.get("x2"):
        extra += "// scale-2 weight measured (cal-<type>-x2): %s; the others use the scale-1 weight\n" % ", ".join(notes["x2"])
    if notes["floored"]:
        extra += "// floored to 1: %s\n" % ", ".join("%s (raw %.4f ns/px)" % (t, v) for t, v in notes["floored"])
    if notes["filled"]:
        extra += "// not measured, set to max %d: %s\n" % (notes["big"], ", ".join(notes["filled"]))
    return ("// ui/v2/meter_weights.inc -- GENERATED by tools/meterfit_v2.py: measured on the Waveshare, %s, tools/meterfit_v2.py.\n"
            "// ns per block pixel, a text block = 1000. A type that could not be measured has the largest.\n"
            "%s"
            "constexpr uint16_t kWeight[B_TOUCHPAD + 1] = {%s};\n"
            "constexpr uint16_t kWeightX2[B_TOUCHPAD + 1] = {%s};   // the same for a block whose text scale is >= 2 (= kWeight where not measured)\n"
            "constexpr uint16_t kWeightBg = %d;\n"
            "constexpr uint16_t kWeightFrame = %d;   // per frame that composed anything: the fixed cost F (band frames); 0 when not measured\n"
            "constexpr uint32_t kWeightPass = %d;   // per compose call (one per strip or region the slice makes): meter units; 0 until fitted\n"
            "constexpr uint32_t kPass[B_TOUCHPAD + 1] = {%s};   // per block per compose call that touches its box: meter units; 0 until fitted\n"
            % (today, extra, ", ".join(str(x) for x in w), ", ".join(str(x) for x in (wx2 or w)), wbg, frame, wpass, ", ".join(str(x) for x in kpass) if kpass else "0"))


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv")
    ap.add_argument("--areas", required=True, help="the themes folder v2calib.py wrote")
    ap.add_argument("--out", required=True)
    ap.add_argument("--max-spread", type=float, default=MAX_SPREAD, metavar="FRACTION", help="largest allowed spread of a theme's run medians, as a fraction of their median (default 0.10; raise it for live content such as the radar)")
    a = ap.parse_args(argv)
    try:
        with open(a.csv, newline="") as fh:
            rows = [{"theme": r["theme"], "run": r["run"], "drawn": int(r["drawn"]), "compose_us": int(r["compose_us"]),
                     "band": int(r.get("band") or 0), "ovl": int(r.get("ovl") or 0),
                     "parts": int(r.get("parts") or 0), "passes": int(r.get("passes") or 0), "touch": int(r.get("touch") or 0)}
                    for r in csv.DictReader(fh)]
        areas = read_areas(a.areas)
        dropped = sum(1 for r in rows if r["theme"].startswith("cal-") and r["band"] == 0 and r["drawn"] < MIN_COVER * areas.get("bg", 0))
        w, wbg, frame, notes, wpass, kpass = fit(rows, areas, a.max_spread)
    except (Refused, OSError, KeyError, IndexError, TypeError, ValueError, csv.Error) as e:
        print("refused: %s" % e, file=sys.stderr)
        return 2
    text = render(w, wbg, datetime.date.today().isoformat(), notes, frame, wpass, None if notes["nopass"] else kpass, notes["wx2"])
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
    if notes["nopass"]:
        print("no pass rows: kWeightPass 0, kPass all 0 (time the themes with the probe's rect runs, parts 1 and 8, and annotate older CSVs)")
    else:
        print("P0 = %.1f us per compose pass (kWeightPass %d)" % (notes["P0_us"], wpass))
        for t, v in notes["pt"].items():
            if t not in notes["pfilled"]:
                print("%s: %.1f us per touching pass (kPass %d)" % (t, v, kpass[TYPES.index(t) + 1]))
        for t, v in notes["pclamped"]:
            print("%s: per-block pass cost %.1f us is negative (noise): clamped to 0" % (t, v))
        if notes["pfilled"]:
            print("no rect pair, kPass 0 (pass cost left in the pixel weight): %s" % ", ".join(notes["pfilled"]))
    if notes["x2"]:
        print("scale-2 weight measured: %s" % ", ".join("%s (%d vs %d at scale 1)" % (t, notes["wx2"][TYPES.index(t) + 1], w[TYPES.index(t) + 1]) for t in notes["x2"]))
    else:
        print("no scale-2 weight measured: kWeightX2 = kWeight")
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
