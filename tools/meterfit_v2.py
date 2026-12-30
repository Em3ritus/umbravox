#!/usr/bin/env python3
"""Fit the v2 meter's block weights from board timings of the calibration themes
(docs/superpowers/specs/2026-12-01-v2-meter-calibration-design.md).

    python3 tools/v2calib.py THEMES
    ... tools/meterprobe_v2.py ... --themes THEMES --out cal.csv
    python3 tools/meterfit_v2.py cal.csv --areas THEMES --out ui/v2/meter_weights.inc
    python3 tools/meterfit_v2.py cal.csv --areas THEMES --e2e --live LIVE.csv --features FEATS_DIR --out ui/v2/meter_weights.inc
    python3 tools/meterfit_v2.py cal.csv --areas THEMES --e2e --relative --live S1.csv --live S2.csv --features FEATS_DIR --out ...
      (--relative: each live theme is fitted as its ratio to the built-in timed in the same --live file, so drift between
      board sessions cancels; absolute time comes from the cal rows only)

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

--e2e (docs/superpowers/specs/2026-12-02-meter-end-to-end-fit-design.md): one scipy NNLS solves bg, frame, pass, kWeight, kWeightX2
and kPass together over the cal rows (full, band and rect-difference rows) and the live rows (--live: the probe CSV of live
themes, one row per frame; a theme's target is the median over runs of each run's mean compose_us, >= 2 runs, spread limit
--max-spread, 0.12 unless given). FEATS_DIR holds live.csv, full.csv, band.csv from sim/v2_features, one row per theme. Each row
is divided by its target (relative error), the cal group and the live group carry half the weight each. A column no row touches
keeps the value in the current ui/v2/meter_weights.inc and is listed. Refused: a fitted value over its type, a non-positive
target, a missing or duplicate features row.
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
US_PER_UNIT = 0.22   # one meter unit in microseconds (ui/v2/meter.h)
PANEL_PX = 480 * 320
COLS = (["bg", "frame", "pass"] + ["w1_" + t for t in TYPES] + ["w2_" + t for t in TYPES] + ["kp_" + t for t in TYPES])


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


def seal_weight(path):
    """kWeightSeal of the file about to be replaced (the fit does not measure it: sim/bench_v2_weights does), 0 when there is none."""
    import re
    try:
        m = re.search(r"kWeightSeal = (\d+);", Path(path).read_text())
    except OSError:
        return 0
    return int(m.group(1)) if m else 0


def em3_weights(path):
    """kWeightEm3 (one per em3 part) of the file about to be replaced: not fitted here either; zeros when there is none."""
    import re
    try:
        m = re.search(r"kWeightEm3\[5\] = \{([\d, ]+)\};", Path(path).read_text())
    except OSError:
        m = None
    return [int(x) for x in m.group(1).split(",")] if m else [0] * 5


def render(w, wbg, today, notes=None, frame=0, wpass=0, kpass=None, wx2=None, seal=0, em3=(0,) * 5):
    notes = notes or {"floored": [], "filled": [], "big": 0}
    extra = ""
    if notes.get("zeroed"):
        extra += "// fitted to 0 (was nonzero): %s\n" % ", ".join("%s (today %d)" % cv for cv in notes["zeroed"])
    if notes.get("odd"):
        extra += "// per-block fixed cost the model lacks: %s\n" % ", ".join("%s (%+.0f us vs F)" % (t, a - notes["F_us"]) for t, a in notes["odd"])
    if notes.get("x2"):
        extra += "// scale-2 weight measured (cal-<type>-x2): %s; the others use the scale-1 weight\n" % ", ".join(notes["x2"])
    if notes.get("floored_zero"):
        extra += "// fitted to 0, set back to the previous value (--floor-zeros): %s\n" % ", ".join("%s (%d)" % cv for cv in notes["floored_zero"])
    if notes.get("kept"):
        extra += "// no calibration or live row measures these, kept from the previous file: %s\n" % ", ".join(notes["kept"])
    if notes["floored"]:
        extra += "// floored to 1: %s\n" % ", ".join("%s (raw %.4f ns/px)" % (t, v) for t, v in notes["floored"])
    if notes["filled"]:
        extra += "// not measured, set to max %d: %s\n" % (notes["big"], ", ".join(notes["filled"]))
    unit = ("// End-to-end fit (--e2e): meter units per 1000 block pixels, one meter unit = %.2f us on the Waveshare.\n" % US_PER_UNIT
            if notes.get("e2e") else "// ns per block pixel, a text block = 1000. A type that could not be measured has the largest.\n")
    return ("// ui/v2/meter_weights.inc -- GENERATED by tools/meterfit_v2.py: measured on the Waveshare, %s, tools/meterfit_v2.py.\n"
            "%s"
            "%s"
            "constexpr uint16_t kWeight[B_TOUCHPAD + 1] = {%s};\n"
            "constexpr uint16_t kWeightX2[B_TOUCHPAD + 1] = {%s};   // the same for a block whose text scale is >= 2 (= kWeight where not measured; --e2e keeps the previous file's)\n"
            "constexpr uint16_t kWeightBg = %d;\n"
            "constexpr uint16_t kWeightFrame = %d;   // per frame that composed anything: the fixed cost F (band frames); 0 when not measured\n"
            "constexpr uint32_t kWeightPass = %d;   // per compose call (one per strip or region the slice makes): meter units; 0 until fitted\n"
            "constexpr uint32_t kPass[B_TOUCHPAD + 1] = {%s};   // per block per compose call that touches its box: meter units; 0 until fitted\n"
            "// the seal block (GRIMOIRE) is not fitted here: sim/bench_v2_weights measures it; kept from the previous file\n"
            "constexpr uint16_t kWeightSeal = %d;\n"
            "// the em3 parts (EM3RITUS: scan, frame, web, gauge, compass) are not fitted here: from timed Scan frames; kept from the previous file\n"
            "constexpr uint16_t kWeightEm3[5] = {%s};\n"
            % (today, unit, extra, ", ".join(str(x) for x in w), ", ".join(str(x) for x in (wx2 or w)), wbg, frame, wpass, ", ".join(str(x) for x in kpass) if kpass else "0", seal, ", ".join(str(x) for x in em3)))


def feature_row(f):
    """A v2_features row (dict, floats) -> its COLS vector. Pixel columns are divided by 1000: a pixel costs w/1000 units."""
    return ([f["bg_px"] / 1000.0, f["frame"], f["passes"]] + [f["px1_" + t] / 1000.0 for t in TYPES]
            + [f["px2_" + t] / 1000.0 for t in TYPES] + [f["touch_" + t] for t in TYPES])


def read_features(path):
    """{theme: row dict of floats} from a v2_features CSV; a repeated theme key is refused."""
    out = {}
    with open(path, newline="") as fh:
        for r in csv.DictReader(fh):
            th = r["theme"]
            if th in out:
                raise Refused("%s: duplicate theme %s (one row per theme)" % (path, th))
            out[th] = {k: (v if k == "theme" else float(v)) for k, v in r.items()}
    return out


def _need(feats, theme, what):
    if theme not in feats:
        raise Refused("%s: no %s features row" % (theme, what))
    return feature_row(feats[theme])


def cal_rows(rows, feats_full, feats_band, max_spread=MAX_SPREAD, panel_px=PANEL_PX):
    """[(name, x, target units)] from the cal themes' timings (live rows skipped): per theme the full row and each band row
    (median of run medians), and per rect pair one difference row (us8 - us1 against the passes and touch differences only)."""
    rows = [r for r in rows if not r.get("live")]
    themes = []
    for r in rows:
        if r["theme"] not in themes:
            themes.append(r["theme"])
    out = []
    for th in themes:
        if any(r["theme"] == th and r["parts"] == 0 and r["band"] == 0 for r in rows):
            x = _need(feats_full, th, "full")
            us = run_medians(rows, th, int(MIN_COVER * panel_px), max_spread=max_spread)
            out.append((th + "/full", x, us / US_PER_UNIT))
        if has_band(rows, th):
            brows = max(r["band"] for r in rows if r["theme"] == th and r["parts"] == 0)
            x = _need(feats_band, th, "band")
            us = run_medians(rows, th, int(MIN_COVER * brows * 480), brows, max_spread=max_spread)
            out.append((th + "/band", x, us / US_PER_UNIT))
        if not th.endswith("-x2"):
            a, b = rect_run(rows, th, 1, max_spread), rect_run(rows, th, 8, max_spread)
            if a and b:
                x = [0.0] * len(COLS)
                x[COLS.index("pass")] = b[1] - a[1]
                t = cal_type(th)
                if t in TYPES:
                    x[COLS.index("kp_" + t)] = b[2] - a[2]
                out.append((th + "/rect", x, (b[0] - a[0]) / US_PER_UNIT))
    return out


def live_rows(rows, feats, max_spread=0.12):
    """[(name, x, target units)] per live theme: the median over runs of each run's mean compose_us (>= 2 runs)."""
    runs = {}
    for r in rows:
        if r.get("live"):
            runs.setdefault(r["theme"], {}).setdefault(r["run"], []).append(r["compose_us"])
    out = []
    for th, rr in runs.items():
        if len(rr) < MIN_RUNS:
            raise Refused("%s: %d live run(s), needs at least %d" % (th, len(rr), MIN_RUNS))
        means = [statistics.mean(v) for v in rr.values()]
        m = statistics.median(means)
        if m <= 0 or (max(means) - min(means)) > max_spread * m:
            raise Refused("%s: live run means %s spread over %d%% of their median (--max-spread FRACTION allows more)" % (th, [round(v) for v in means], round(max_spread * 100)))
        out.append((th, _need(feats, th, "live"), m / US_PER_UNIT))
    return out


def relative_rows(rows, feats, max_spread=0.12, ref="builtin"):
    """[(name, x_theme, x_ref, ratio)] per live theme other than ref: its board time over the same rows' ref time. Pass one
    session's rows per call, so the board's drift between sessions cancels."""
    live = {n: (x, t) for n, x, t in live_rows(rows, feats, max_spread)}
    if ref not in live:
        raise Refused("no live %s rows: the relative fit needs the reference theme timed in the same session" % ref)
    xb, tb = live[ref]
    return [(n, x, xb, t / tb) for n, (x, t) in live.items() if n != ref]


def rel_as_rows(rel):
    """rel rows as (name, x, 0) with x = x_theme - r * x_ref, so zero_fits sees every column either side touches."""
    return [(n, [a - r * b for a, b in zip(xt, xb)], 0) for n, xt, xb, r in rel]


def floor_zeros(w, zeroed):
    """A copy of w with each (col, today) in zeroed set back to today's value (--floor-zeros)."""
    out = dict(w)
    for c, v in zeroed:
        out[c] = v
    return out


def _limit(col):
    return 2 ** 32 - 1 if col == "pass" or col.startswith("kp_") else 65535


def zero_fits(cal, live, w, today):
    """[(col, today)] for each column some row touches whose today's value is > 0 and whose fitted value is 0."""
    return [(c, today[c]) for i, c in enumerate(COLS)
            if today[c] > 0 and w[c] == 0 and any(x[i] != 0 for _, x, _ in list(cal) + list(live))]


def e2e_fit(cal, live, today, rel=()):
    """(weights {col: int}, report [str]). One NNLS over the cal rows, the live rows and the rel rows (relative_rows: the
    predicted theme/reference ratio should equal the board's), each row relative to its target, each group carrying an
    equal share of the weight. Columns no row touches keep today[col]."""
    import numpy as np
    from scipy.optimize import nnls
    rows = [("cal", n, x, t) for n, x, t in cal] + [("live", n, x, t) for n, x, t in live]
    if not rows and not rel:
        raise Refused("no rows to fit")
    for g, n, x, t in rows:
        if not t > 0:
            raise Refused("%s: target %.1f units is not positive (noise or a wrong count)" % (n, t))
    for n, xt, xb, r in rel:
        if not r > 0:
            raise Refused("%s: board ratio %.3f is not positive" % (n, r))
    # rel row: (x_theme - r * x_ref) . w = 0, scaled by r * x_ref . today so its residual reads as a fraction of the ratio
    tv = np.array([float(today[c]) for c in COLS])
    eq = [(g, np.array(x, dtype=float), t, t) for g, n, x, t in rows]
    for n, xt, xb, r in rel:
        xb_ = np.array(xb, dtype=float)
        eq.append(("rel", np.array(xt, dtype=float) - r * xb_, 0.0, max(r * float(np.dot(xb_, tv)), 1e-9)))
    X = np.array([e[1] for e in eq])
    y = np.array([e[2] for e in eq])
    norm = np.array([e[3] for e in eq])
    groups = [g for g in ("cal", "live", "rel") if any(e[0] == g for e in eq)]
    scale = np.array([np.sqrt(1.0 / len(groups) / sum(1 for q in eq if q[0] == e[0])) for e in eq])
    used = [i for i in range(len(COLS)) if np.any(X[:, i] != 0)]
    A = (X[:, used] / norm[:, None]) * scale[:, None]
    sol, _ = nnls(A, (y / norm) * scale, maxiter=50 * len(COLS))
    w, report = {}, []
    for c in COLS:
        w[c] = int(today[c])
    for j, i in enumerate(used):
        c = COLS[i]
        v = int(round(sol[j]))
        if v > _limit(c):
            raise Refused("%s: fitted %.0f exceeds its type (max %d)" % (c, sol[j], _limit(c)))
        w[c] = v
    wv = np.array([w[c] for c in COLS], dtype=float)
    err = {g: [] for g in groups}
    for g, n, x, t in rows:
        pred = float(np.dot(x, wv))
        e = 100.0 * (pred - t) / t
        err[g].append(abs(e))
        report.append("%s %s: measured %.0f us, predicted %.0f us (%+.1f%%)" % (g, n, t * US_PER_UNIT, pred * US_PER_UNIT, e))
    for n, xt, xb, r in rel:
        pb = float(np.dot(xb, wv))
        pr = float(np.dot(xt, wv)) / pb if pb > 0 else float("inf")
        e = 100.0 * (pr - r) / r
        err["rel"].append(abs(e))
        report.append("rel %s: board ratio %.3f, predicted %.3f (%+.1f%%)" % (n, r, pr, e))
    z = zero_fits(list(cal) + rel_as_rows(rel), live, w, today)
    if z:
        report.append("WARNING: fitted to 0 (was nonzero): " + ", ".join("%s (today %d)" % cv for cv in z))
    for g in groups:
        report.append("%s group: mean abs error %.1f%% over %d row(s)" % (g, sum(err[g]) / len(err[g]), len(err[g])))
    for i, c in enumerate(COLS):
        if i not in used:
            report.append("%s: no row touches it, kept today's %d" % (c, w[c]))
        else:
            report.append("%s: %d -> %d" % (c, today[c], w[c]))
    return w, report


def read_inc(path):
    """{col: int} from a meter_weights.inc."""
    import re
    text = Path(path).read_text()

    def arr(name):
        m = re.search(name + r"\[B_TOUCHPAD \+ 1\] = \{([^}]*)\}", text)
        if not m:
            raise Refused("%s: no %s" % (path, name))
        return [int(v) for v in m.group(1).split(",")][1:]

    def one(name):
        m = re.search(name + r" = (\d+);", text)
        if not m:
            raise Refused("%s: no %s" % (path, name))
        return int(m.group(1))
    out = {"bg": one("kWeightBg"), "frame": one("kWeightFrame"), "pass": one("kWeightPass")}
    for pre, name in (("w1_", "kWeight"), ("w2_", "kWeightX2"), ("kp_", "kPass")):
        for t, v in zip(TYPES, arr(name)):
            out[pre + t] = v
    return out


def load_rows(path):
    with open(path, newline="") as fh:
        return [{"theme": r["theme"], "run": r["run"], "drawn": int(r["drawn"]), "compose_us": int(r["compose_us"]),
                 "band": int(r.get("band") or 0), "ovl": int(r.get("ovl") or 0),
                 "parts": int(r.get("parts") or 0), "passes": int(r.get("passes") or 0), "touch": int(r.get("touch") or 0),
                 "live": int(r.get("live") or 0)}
                for r in csv.DictReader(fh)]


def main_e2e(a):
    rows = load_rows(a.csv)
    areas = read_areas(a.areas)
    fd = Path(a.features)
    ffull, fband, flive = (read_features(fd / n) for n in ("full.csv", "band.csv", "live.csv"))
    today = read_inc(ROOT / "ui" / "v2" / "meter_weights.inc")
    cal = cal_rows(rows, ffull, fband, a.max_spread, areas.get("bg", PANEL_PX))
    spread = a.max_spread if a.max_spread_set else 0.12
    live, rel = [], []
    for path in a.live:
        if a.relative:
            rel += relative_rows(load_rows(path), flive, spread)
        else:
            live += live_rows(load_rows(path), flive, spread)
    w, report = e2e_fit(cal, live, today, rel=rel)
    zeroed = zero_fits(list(cal) + rel_as_rows(rel), live, w, today)
    floored = zeroed if a.floor_zeros else []
    if floored:
        w = floor_zeros(w, floored)
        zeroed = []
        report.append("--floor-zeros: set back to today's: " + ", ".join("%s (%d)" % cv for cv in floored))
    kept = [c for c in COLS if any(line == "%s: no row touches it, kept today's %d" % (c, w[c]) for line in report)]
    for line in report:
        print(line)
    wx2 = [0] + [w["w2_" + t] for t in TYPES]
    text = render([0] + [w["w1_" + t] for t in TYPES], w["bg"], datetime.date.today().isoformat(), {"floored": [], "filled": [], "big": 0, "zeroed": zeroed, "e2e": True, "kept": kept, "floored_zero": floored}, w["frame"], w["pass"],
                  [0] + [w["kp_" + t] for t in TYPES], wx2, seal_weight(a.out), em3_weights(a.out))
    tmp = Path(a.out).with_name(Path(a.out).name + ".tmp")
    tmp.write_text(text)
    tmp.replace(a.out)
    print("wrote %s" % a.out)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("csv")
    ap.add_argument("--areas", required=True, help="the themes folder v2calib.py wrote")
    ap.add_argument("--out", required=True)
    ap.add_argument("--max-spread", type=float, default=MAX_SPREAD, metavar="FRACTION", help="largest allowed spread of a theme's run medians, as a fraction of their median (default 0.10; raise it for live content such as the radar)")
    ap.add_argument("--e2e", action="store_true", help="end-to-end NNLS fit over the cal rows and the live rows (needs --live and --features)")
    ap.add_argument("--live", action="append", help="the probe CSV of the live themes (--e2e); give it once per board session")
    ap.add_argument("--floor-zeros", action="store_true", help="a weight the fit sets to 0 keeps the current file's value (--e2e)")
    ap.add_argument("--relative", action="store_true", help="fit each live theme as its ratio to the same file's builtin (--e2e)")
    ap.add_argument("--features", help="folder with live.csv, full.csv and band.csv written by sim/v2_features (--e2e)")
    a = ap.parse_args(argv)
    a.max_spread_set = any(x == "--max-spread" or x.startswith("--max-spread=") for x in argv)
    if a.e2e:
        if not a.live or not a.features:
            print("refused: --e2e needs --live and --features", file=sys.stderr)
            return 2
        try:
            main_e2e(a)
        except (Refused, OSError, KeyError, IndexError, TypeError, ValueError, csv.Error) as e:
            print("refused: %s" % e, file=sys.stderr)
            return 2
        return 0
    try:
        rows = load_rows(a.csv)
        areas = read_areas(a.areas)
        dropped = sum(1 for r in rows if r["theme"].startswith("cal-") and r["band"] == 0 and r["drawn"] < MIN_COVER * areas.get("bg", 0))
        w, wbg, frame, notes, wpass, kpass = fit(rows, areas, a.max_spread)
    except (Refused, OSError, KeyError, IndexError, TypeError, ValueError, csv.Error) as e:
        print("refused: %s" % e, file=sys.stderr)
        return 2
    text = render(w, wbg, datetime.date.today().isoformat(), notes, frame, wpass, None if notes["nopass"] else kpass, notes["wx2"], seal_weight(a.out), em3_weights(a.out))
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
