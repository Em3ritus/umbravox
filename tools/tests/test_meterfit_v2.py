"""tools/meterfit_v2.py: fit the v2 meter weights from calibration timings (synthetic CSVs of known weights)."""
import contextlib
import csv
import io
import importlib.util
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("meterfit_v2", ROOT / "tools" / "meterfit_v2.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
cal = importlib.util.spec_from_file_location("v2calib", ROOT / "tools" / "v2calib.py")
v2calib = importlib.util.module_from_spec(cal)
cal.loader.exec_module(v2calib)

TYPES = v2calib.TYPES
TRUE = {t: 400 + 350 * i for i, t in enumerate(TYPES)}
TRUE["text"] = 1000
TRUE_BG = 160


BAND_ROWS = 40          # a synthetic band: 40 of 320 rows, full width; the block's overlap is half its area


def build(dirpath, true=TRUE, runs=3, jitter=0.0, skip=(), drop_run_of=None, partial=False, F=None, extra=None, ovl_full=(), band_drawn=None, P0=None, PT=None, x2=None):
    """A themes dir (the real generator) and a CSV whose timings follow the model for the true weights (ns/px). P0 (us per compose
    pass) and PT ({type: us per touching pass}; a type not in it has none): the CSV then has the parts, passes, touch columns
    and a rect pair (parts 1, 8) per theme in PT and cal-empty. x2 ({type: true ns/px at scale 2}): a cal-<type>-x2 folder's rows
    for each (its rect pair, with P0 > 0, costs 3x the type's: it must be ignored)."""
    themes = Path(dirpath) / "themes"
    v2calib.generate(str(themes))
    areas = mod.read_areas(themes)
    rows = []
    extra = extra or {}
    pt_of = lambda t: 0 if t == "empty" else PT.get(t, 0) if P0 is not None else 0
    PASS = {"full": (20, 5), "band": (3, 2)}           # passes, touch of a full / band row (a block theme; empty touches nothing)
    x2 = x2 or {}
    for name in ["cal-empty"] + ["cal-" + t for t in TYPES] + ["cal-%s-x2" % t for t in x2]:
        t = mod.cal_type(name)
        key = name[4:]
        is2 = name.endswith("-x2")
        tw = x2[t] if is2 else true.get(t)           # this folder's true ns/px
        area = areas[key] if t != "empty" else 0
        us = TRUE_BG * 480 * 320 / 1000.0
        if t != "empty":
            if t in skip and not is2:
                continue
            us += tw * area / 1000.0
        pc = lambda kind: (PASS[kind][0], 0 if t == "empty" else PASS[kind][1]) if P0 is not None else ()
        cost = lambda c: P0 * c[0] + pt_of(t) * c[1] if c else 0
        for run in range(runs if name != drop_run_of else 1):
            f = 1 + jitter * run
            for k in range(5):
                rows.append([name, run, 0, 153600, round((us + (F or 0) + extra.get(t, 0) + cost(pc("full"))) * f)] + ([0, 0] if F is not None else []) + ([0, *pc("full")] if P0 is not None else []))
            if F is not None:    # the same theme at one band: F + bg*bandpx + w*overlap (+ the type's own extra)
                bpx = BAND_ROWS * 480
                ovl = 0 if t == "empty" else area if t in ovl_full else area // 2
                bus = TRUE_BG * bpx / 1000.0 + (tw * ovl / 1000.0 if t != "empty" else 0) + F + extra.get(t, 0) + cost(pc("band"))
                for k in range(5):
                    rows.append([name, run, 0, band_drawn or bpx, round(bus * f), BAND_ROWS, ovl] + ([0, *pc("band")] if P0 is not None else []))
            if P0 is not None and (t == "empty" or t in PT):    # a rect pair: 256 rows, 16 strips; 1 region or 8
                for parts in (1, 8):
                    c = (16 * parts, 0 if t == "empty" else 16 * parts)
                    for k in range(5):
                        rows.append([name, run, 0, 256 * 240, round((20000 + cost(c) * (3 if is2 else 1)) * f), 256, 0, parts, *c])
            if partial:
                rows.append([name, run, 0, 1000, 1] + ([0, 0] if F is not None else []) + ([0, 0, 0] if P0 is not None else []))   # a partial frame: must be dropped, not median-mixed
    csvp = Path(dirpath) / "cal.csv"
    with open(csvp, "w", newline="") as fh:
        head = ["theme", "run", "screen", "drawn", "compose_us"] + (["band", "ovl"] if F is not None else []) + (["parts", "passes", "touch"] if P0 is not None else [])
        csv.writer(fh).writerows([head] + rows)
    return themes, csvp


def run(themes, csvp, out):
    return mod.main([str(csvp), "--areas", str(themes), "--out", str(out)])


def parse(text):
    w = [int(x) for x in re.search(r"kWeight\[B_TOUCHPAD \+ 1\] = \{([^}]*)\}", text).group(1).split(",")]
    return w, int(re.search(r"kWeightBg = (\d+);", text).group(1)), int(re.search(r"kWeightFrame = (\d+);", text).group(1))


class Fit(unittest.TestCase):
    def test_round_trip_within_2_percent(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d)
            out = Path(d) / "w.inc"
            self.assertEqual(run(themes, csvp, out), 0)
            w, bg, frame = parse(out.read_text())
            self.assertEqual(w[0], 0)
            self.assertEqual(frame, 0)
            for i, t in enumerate(TYPES, 1):
                self.assertLess(abs(w[i] - TRUE[t]) / TRUE[t], 0.02, t)
            self.assertLess(abs(bg - TRUE_BG) / TRUE_BG, 0.02)
            self.assertIn("measured on the Waveshare", out.read_text())
            self.assertIn("tools/meterfit_v2.py", out.read_text())

    def test_band_rows_recover_F_and_weights(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900)                 # 900 us fixed per frame
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(run(themes, csvp, out), 0)
            w, bg, frame = parse(out.read_text())
            for i, t in enumerate(TYPES, 1):
                self.assertLess(abs(w[i] - TRUE[t]) / TRUE[t], 0.02, t)
            self.assertLess(abs(bg - TRUE_BG) / TRUE_BG, 0.02)
            # kWeightFrame = F in the meter's units (text = 1000 ns/px scale: units of us * k, k = 1000 / text ns = 1)
            self.assertLess(abs(frame - 900), 20)
            self.assertNotIn("differs from F", buf.getvalue())

    def test_band_type_intercept_differing_from_F_is_noted(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900, extra={"map": 3000})     # map has 3 ms of its own fixed cost
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(run(themes, csvp, out), 0)
            so = buf.getvalue()
            self.assertIn("map: intercept", so)
            self.assertIn("differs from F", so)
            self.assertNotIn("text: intercept 900 us differs", so)
            self.assertIn("// per-block fixed cost the model lacks: map", out.read_text())

    def test_skipped_intercept_check_is_reported_per_type(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900, ovl_full=("text", "button"))
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(run(themes, csvp, out), 0)
            so = buf.getvalue()
            self.assertIn("text: intercept skipped (block not larger than its band overlap)", so)
            self.assertIn("button: intercept skipped", so)
            self.assertNotIn("map: intercept skipped", so)

    def test_full_size_band_rows_are_refused_not_called_no_band_rows(self):    # old firmware repaints everything for a band command
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900, band_drawn=153600)
            out = Path(d) / "w.inc"
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                self.assertEqual(run(themes, csvp, out), 2)
            self.assertIn("full", err.getvalue())
            self.assertFalse(out.exists())

    def test_nonpositive_background_cost_is_refused(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900)
            lines = csvp.read_text().splitlines()
            # the empty theme's band frames as slow as its full ones: bg_us = 0
            lines = [re.sub(r",\d+,40,0$", ",%d,40,0" % round(160 * 153600 / 1000.0 + 900), l) if l.startswith("cal-empty,") and l.endswith(",40,0") else l for l in lines]
            csvp.write_text("\n".join(lines) + "\n")
            out = Path(d) / "w.inc"
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                self.assertEqual(run(themes, csvp, out), 2)
            self.assertFalse(out.exists())

    def test_negative_F_is_clamped_with_a_note(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=-600)
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(run(themes, csvp, out), 0)
            self.assertIn("F came out negative", buf.getvalue())
            self.assertEqual(parse(out.read_text())[2], 0)

    def test_full_only_csv_still_fits_with_F_zero_and_a_note(self):
        rc, so, inc = self.go()
        self.assertEqual(rc, 0)
        self.assertEqual(parse(inc)[2], 0)
        self.assertIn("no band rows: F = 0", so)

    def test_pass_costs_recovered_with_F_bg_and_weights(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900, P0=40, PT={"text": 100, "value": 150})
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(run(themes, csvp, out), 0)
            text = out.read_text()
            w, bg, frame = parse(text)
            for i, t in enumerate(TYPES, 1):
                self.assertLess(abs(w[i] - TRUE[t]) / TRUE[t], 0.01, t)
            self.assertLess(abs(bg - TRUE_BG) / TRUE_BG, 0.01)
            self.assertLess(abs(frame - 900) / 900, 0.01)
            wpass = int(re.search(r"kWeightPass = (\d+);", text).group(1))
            kpass = [int(x) for x in re.search(r"kPass\[B_TOUCHPAD \+ 1\] = \{([^}]*)\}", text).group(1).split(",")]
            self.assertLess(abs(wpass - 40) / 40, 0.01)          # text = 1000 ns/px: k = 1, meter units = us
            self.assertEqual(len(kpass), 16)
            self.assertEqual(kpass[0], 0)
            self.assertLess(abs(kpass[1] - 100) / 100, 0.01)     # text
            self.assertLess(abs(kpass[2] - 150) / 150, 0.01)     # value
            self.assertEqual(kpass[3:], [0] * 13)                  # no rect pair: no pass cost (it stays in the pixel weight)
            self.assertIn("no rect pair, kPass 0 (pass cost left in the pixel weight): picture", buf.getvalue())
            self.assertIn("P0 = ", buf.getvalue())

    def test_fit_returns_six_values(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900, P0=40, PT={"text": 100})
            rows = [{"theme": r["theme"], "run": r["run"], "drawn": int(r["drawn"]), "compose_us": int(r["compose_us"]), "band": int(r["band"]),
                     "ovl": int(r["ovl"]), "parts": int(r["parts"]), "passes": int(r["passes"]), "touch": int(r["touch"])}
                    for r in csv.DictReader(open(csvp))]
            w, bg, frame, notes, wpass, kpass = mod.fit(rows, mod.read_areas(themes))
            self.assertEqual((len(w), len(kpass), notes["nopass"], notes["pfilled"] == [t for t in TYPES if t != "text"]), (16, 16, False, True))

    def test_no_rect_rows_gives_pass_zero_and_says_so(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900)
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(run(themes, csvp, out), 0)
            text = out.read_text()
            self.assertIn("kWeightPass = 0;", text)
            self.assertIn("kPass[B_TOUCHPAD + 1] = {0};", text)
            self.assertIn("no pass rows", buf.getvalue())

    def test_nonpositive_P0_is_refused(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900, P0=-5, PT={"text": 0})
            out = Path(d) / "w.inc"
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                self.assertEqual(run(themes, csvp, out), 2)
            self.assertFalse(out.exists())
            self.assertIn("per-pass", err.getvalue())

    def test_a_clearly_negative_block_pass_cost_is_refused_and_a_small_one_clamped(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900, P0=40, PT={"text": -20})      # below -10% of P0 (-4)
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                self.assertEqual(run(themes, csvp, Path(d) / "w.inc"), 2)
            self.assertIn("cal-text", err.getvalue())
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900, P0=40, PT={"text": -2, "value": 50})
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(run(themes, csvp, out), 0)
            kpass = [int(x) for x in re.search(r"kPass\[B_TOUCHPAD \+ 1\] = \{([^}]*)\}", out.read_text()).group(1).split(",")]
            self.assertEqual(kpass[1], 0)
            self.assertIn("clamped to 0", buf.getvalue())

    def x2_of(self, text):
        return [int(x) for x in re.search(r"kWeightX2\[B_TOUCHPAD \+ 1\] = \{([^}]*)\}", text).group(1).split(",")]

    def test_x2_folder_recovers_a_separate_scale_2_weight(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=900, P0=40, PT={"text": 100, "value": 150}, x2={"value": 640})
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(run(themes, csvp, out), 0)
            text = out.read_text()
            w, bg, frame = parse(text)
            x2 = self.x2_of(text)
            iv = TYPES.index("value") + 1
            self.assertEqual(len(x2), 16)
            self.assertLess(abs(w[iv] - TRUE["value"]) / TRUE["value"], 0.01)
            self.assertLess(abs(x2[iv] - 640) / 640, 0.01)
            self.assertEqual([x2[i] for i in range(16) if i != iv], [w[i] for i in range(16) if i != iv])    # unmeasured: the scale-1 weight
            kpass = [int(x) for x in re.search(r"kPass\[B_TOUCHPAD \+ 1\] = \{([^}]*)\}", text).group(1).split(",")]
            self.assertLess(abs(kpass[iv] - 150) / 150, 0.01)         # the x2 rect pair (3x) is ignored: kPass stays the scale-1 pair's
            self.assertIn("scale-2 weight measured: value", buf.getvalue())

    def test_no_x2_rows_means_kWeightX2_equals_kWeight(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d)
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(run(themes, csvp, out), 0)
            text = out.read_text()
            self.assertEqual(self.x2_of(text), parse(text)[0])
            self.assertIn("no scale-2 weight measured", buf.getvalue())

    def test_render_writes_the_x2_line(self):
        w = [0] + [100 + i for i in range(15)]
        text = mod.render(w, 5, "2026-01-01")
        self.assertIn("constexpr uint16_t kWeightX2[B_TOUCHPAD + 1] = {%s};" % ", ".join(map(str, w)), text)
        w2 = list(w); w2[2] = 7
        self.assertIn("kWeightX2[B_TOUCHPAD + 1] = {%s};" % ", ".join(map(str, w2)), mod.render(w, 5, "2026-01-01", wx2=w2))

    def test_checked_in_file_has_a_full_x2_line(self):     # the scale-2 weights are measured now, so they may differ from kWeight
        real = (ROOT / "ui" / "v2" / "meter_weights.inc").read_text()
        w = [int(x) for x in re.search(r"kWeight\[B_TOUCHPAD \+ 1\] = \{([^}]*)\}", real).group(1).split(",")]
        x2 = self.x2_of(real)
        self.assertEqual(len(x2), len(w))
        self.assertEqual(x2[0], 0)
        self.assertTrue(all(v > 0 for v in x2[1:]))

    def test_same_shape_as_checked_in_file(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d)
            out = Path(d) / "w.inc"
            run(themes, csvp, out)
            real = (ROOT / "ui" / "v2" / "meter_weights.inc").read_text()
            shape = lambda s: [re.sub(r"\{[^}]*\}|= \d+;", "= N;", l) for l in s.splitlines() if not l.startswith("//")]
            self.assertEqual(shape(out.read_text()), shape(real))
            snippet = Path(d) / "s.cpp"
            snippet.write_text("#include <cstdint>\nenum { B_TOUCHPAD = 15 };\n" + out.read_text() + "int main(){return 0;}\n")
            r = subprocess.run(["g++", "-fsyntax-only", str(snippet)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)

    def test_keeps_the_weights_it_does_not_fit(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d)
            out = Path(d) / "w.inc"
            out.write_text("constexpr uint16_t kWeightSeal = 1041;\nconstexpr uint16_t kWeightEm3[5] = {1000, 125, 640, 750, 805};\n")
            run(themes, csvp, out)
            self.assertIn("kWeightSeal = 1041;", out.read_text())
            self.assertIn("kWeightEm3[5] = {1000, 125, 640, 750, 805};", out.read_text())

    def test_unmeasurable_type_gets_largest(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d)
            import shutil
            shutil.rmtree(themes / "cal-touchpad")
            out = Path(d) / "w.inc"
            self.assertEqual(run(themes, csvp, out), 0)
            w, _, _ = parse(out.read_text())
            self.assertEqual(w[-1], max(w[1:-1]))

    def refuses(self, **kw):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, **kw)
            out = Path(d) / "w.inc"
            self.assertEqual(run(themes, csvp, out), 2)
            self.assertFalse(out.exists())

    def test_refuses_spread(self):
        self.refuses(jitter=0.15)

    def test_max_spread_option_allows_an_11_percent_spread(self):    # medians 1, 1.055, 1.11: spread 10.4%
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, jitter=0.055)
            out = Path(d) / "w.inc"
            self.assertEqual(run(themes, csvp, out), 2)
            self.assertFalse(out.exists())
            self.assertEqual(mod.main([str(csvp), "--areas", str(themes), "--out", str(out), "--max-spread", "0.12"]), 0)
            self.assertTrue(out.exists())

    def test_refusal_names_the_option(self):
        import contextlib, io
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, jitter=0.15)
            err = io.StringIO()
            with contextlib.redirect_stderr(err):
                self.assertEqual(run(themes, csvp, Path(d) / "w.inc"), 2)
            self.assertIn("--max-spread", err.getvalue())

    def test_refuses_missing_type(self):
        self.refuses(skip=("radar",))

    def test_refuses_one_run(self):
        self.refuses(runs=1)

    def test_refuses_negative_weight(self):
        bad = dict(TRUE)
        bad["chart"] = -300
        self.refuses(true=bad)

    def test_refusal_leaves_existing_file(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, jitter=0.15)
            out = Path(d) / "w.inc"
            out.write_text("keep")
            self.assertEqual(run(themes, csvp, out), 2)
            self.assertEqual(out.read_text(), "keep")

    def go(self, **kw):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, **kw)
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = run(themes, csvp, out)
            return rc, buf.getvalue(), out.read_text() if out.exists() else None

    def test_floored_type_is_reported(self):
        z = dict(TRUE)
        z["badge"] = 0
        rc, so, inc = self.go(true=z)
        self.assertEqual(rc, 0)
        self.assertIn("floored to 1: badge", so)
        self.assertIn("// floored to 1: badge", inc)
        self.assertEqual(parse(inc)[0][TYPES.index("badge") + 1], 1)

    def test_filled_type_is_reported(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d)
            import shutil
            shutil.rmtree(themes / "cal-touchpad")
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                run(themes, csvp, out)
            mx = max(parse(out.read_text())[0])
            self.assertIn("not measured, set to max %d: touchpad" % mx, buf.getvalue())
            self.assertIn("// not measured, set to max %d: touchpad" % mx, out.read_text())

    def test_partial_frames_dropped_and_counted(self):
        rc, so, inc = self.go(partial=True)
        self.assertEqual(rc, 0)
        self.assertIn("dropped 48 partial-frame row(s)", so)
        self.assertLess(abs(parse(inc)[0][2] - TRUE["value"]) / TRUE["value"], 0.02)

    def test_refuses_run_with_only_partial_frames(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d)
            lines = csvp.read_text().splitlines()
            lines = [l.replace(",153600,", ",100,") if l.startswith("cal-text,1,") else l for l in lines]
            csvp.write_text("\n".join(lines) + "\n")
            out = Path(d) / "w.inc"
            self.assertEqual(run(themes, csvp, out), 2)
            self.assertFalse(out.exists())

    def test_clean_refusal_missing_binary_and_bad_csv(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d)
            out = Path(d) / "w.inc"
            csvp.write_text("theme,run,screen\ncal-text,0,1\n")
            self.assertEqual(run(themes, csvp, out), 2)
            csvp.write_text("theme,run,screen,drawn,compose_us\ncal-text,0,1,153600,abc\n")
            self.assertEqual(run(themes, csvp, out), 2)
            self.assertEqual(run(themes, Path(d) / "nope.csv", out), 2)
            self.assertFalse(out.exists())
            themes2, csv2 = build(d)
            old = mod.ROOT
            mod.ROOT = Path(d)
            try:
                self.assertEqual(run(themes2, csv2, out), 2)
            finally:
                mod.ROOT = old
            self.assertFalse(out.exists())

    def test_bare_bg_line_and_csv_error_are_clean_refusals(self):
        import unittest.mock as um
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d)
            out = Path(d) / "w.inc"
            fake = um.Mock(returncode=0, stdout="bg\ntype text area 10\n", stderr="")
            with um.patch.object(mod.subprocess, "run", return_value=fake):
                self.assertEqual(run(themes, csvp, out), 2)
            with um.patch.object(mod.csv, "DictReader", side_effect=mod.csv.Error("bad")):
                self.assertEqual(run(themes, csvp, out), 2)
            self.assertFalse(out.exists())

    def test_floored_names_carry_their_raw_ns_per_px_in_the_inc(self):
        z = dict(TRUE)
        z["badge"] = 0
        rc, so, inc = self.go(true=z)
        self.assertRegex(inc, r"// floored to 1: badge \(raw -?[0-9.]+ ns/px\)")

    def test_refuses_no_bg_line_and_zero_area(self):
        import unittest.mock as um
        for stdout in ("screen x engine - s 0\ntype text area 10\n", "bg 153600\ntype text area 0\n"):
            with tempfile.TemporaryDirectory() as d:
                themes, csvp = build(d)
                out = Path(d) / "w.inc"
                fake = um.Mock(returncode=0, stdout=stdout, stderr="")
                with um.patch.object(mod.subprocess, "run", return_value=fake):
                    self.assertEqual(run(themes, csvp, out), 2)
                self.assertFalse(out.exists())


# ---- end-to-end NNLS fit -------------------------------------------------------------------------------------------------
import random


def feat(**kw):
    f = {"theme": "x", "frames": 1, "bg_px": 0, "frame": 0, "passes": 0}
    for t in TYPES:
        f["px1_" + t] = f["px2_" + t] = f["touch_" + t] = 0
    f.update(kw)
    return f


def row(theme, us, run=0, drawn=153600, band=0, ovl=0, parts=0, passes=0, touch=0, live=0):
    return {"theme": theme, "run": str(run), "drawn": drawn, "compose_us": us, "band": band, "ovl": ovl, "parts": parts,
            "passes": passes, "touch": touch, "live": live}


SYN_COLS = ["bg", "frame", "pass", "w1_text", "w1_value", "w2_value", "kp_text", "kp_value"]
SYN_W = {"bg": 700.0, "frame": 9000.0, "pass": 300.0, "w1_text": 4000.0, "w1_value": 7000.0, "w2_value": 9000.0, "kp_text": 500.0, "kp_value": 800.0}


def syn(w=None, live_shift=0.0, seed=3, n_live=2):
    """(rows, ffull, fband, flive) whose compose_us follow the chosen weights (units) exactly."""
    w = dict(SYN_W if w is None else w)
    rnd = random.Random(seed)
    ffull, fband, flive, rows = {}, {}, {}, []

    def us(f):
        x = mod.feature_row(f)
        return sum(a * w.get(c, 0.0) for a, c in zip(x, mod.COLS)) * mod.US_PER_UNIT

    def put(theme, f, **kw):
        for run in range(3):
            for _ in range(3):
                rows.append(row(theme, round(us(f) * 1000) / 1000.0, run, **kw))

    for t in ["empty", "text", "value", "value-x2"]:
        th = "cal-" + t
        ty = mod.cal_type(th)
        px = {} if ty == "empty" else ({"px2_value": rnd.randint(2000, 9000)} if t.endswith("x2") else {"px1_" + ty: rnd.randint(2000, 9000) * 10})
        tch = {} if ty == "empty" else {"touch_" + ty: rnd.randint(3, 9)}
        ffull[th] = feat(theme=th, bg_px=153600, frame=1, passes=rnd.randint(10, 30), **px, **tch)
        put(th, ffull[th], drawn=153600)
        pxb = {k: v // 2 for k, v in px.items()}
        fband[th] = feat(theme=th, bg_px=19200, frame=1, passes=rnd.randint(2, 6), **pxb, **{k: 2 for k in tch})
        put(th, fband[th], drawn=19200, band=40, ovl=1)
    for t in ["empty", "text", "value"]:                      # a rect pair: only passes and touch differ
        th = "cal-" + t
        for parts, ps, tc in ((1, 16, 16), (8, 128, 128)):
            fa = feat(passes=ps, **({} if t == "empty" else {"touch_" + t: tc}))
            for run in range(3):
                for _ in range(3):
                    rows.append(row(th, round(sum(a * w.get(c, 0.0) for a, c in zip(mod.feature_row(fa), mod.COLS)) * mod.US_PER_UNIT * 1000) / 1000.0
                                    + 20000, run, drawn=61440, band=256, parts=parts, passes=ps, touch=0 if t == "empty" else tc))
    for i in range(n_live):
        th = "live%d" % i
        flive[th] = feat(theme=th, bg_px=153600, frame=1, passes=rnd.randint(10, 40), px1_text=rnd.randint(1000, 90000),
                         px1_value=rnd.randint(1000, 90000), px2_value=rnd.randint(1000, 90000), touch_text=rnd.randint(1, 9), touch_value=rnd.randint(1, 9))
        target = us(flive[th]) + (live_shift if i == 0 else 0)
        for run in range(2):
            for k in range(4):
                rows.append(row(th, round((target + (k - 1.5) * 50) * 1000) / 1000.0, run, live=1))     # frames average to the target
    return rows, ffull, fband, flive


def syn_fit(**kw):
    rows, ffull, fband, flive = syn(**kw)
    cal = mod.cal_rows(rows, ffull, fband, 0.10)
    live = mod.live_rows(rows, flive, 0.12)
    return cal, live


TODAY = {c: 77 for c in mod.COLS} if hasattr(mod, "COLS") else {}


class EndToEnd(unittest.TestCase):
    def test_cols(self):
        self.assertEqual(mod.COLS[:3], ["bg", "frame", "pass"])
        self.assertEqual(len(mod.COLS), 3 + 3 * len(TYPES))
        f = feat(bg_px=2000, frame=1, passes=4, px1_text=3000, px2_value=5000, touch_group=6)
        x = mod.feature_row(f)
        self.assertEqual(x[mod.COLS.index("bg")], 2.0)
        self.assertEqual(x[mod.COLS.index("frame")], 1)
        self.assertEqual(x[mod.COLS.index("w1_text")], 3.0)
        self.assertEqual(x[mod.COLS.index("w2_value")], 5.0)
        self.assertEqual(x[mod.COLS.index("kp_group")], 6)

    def test_e2e_recovers_known_weights(self):
        cal, live = syn_fit()
        w, report = mod.e2e_fit(cal, live, TODAY)
        for c, v in SYN_W.items():
            self.assertLessEqual(abs(w[c] - v), 1, c)
        for c in mod.COLS:
            if c not in SYN_W:
                self.assertEqual(w[c], 77, c)

    def test_nnls_matches_analytic_on_synthetic(self):
        with tempfile.TemporaryDirectory() as d:
            pt = {"text": 70.0, "value": 40.0, "group": 90.0}
            themes, csvp = build(d, F=2000, P0=100.0, PT=pt)
            rows = mod.load_rows(csvp)
            areas = mod.read_areas(themes)
            ffull, fband = {}, {}
            for t in ["empty"] + TYPES:
                th = "cal-" + t
                if t != "empty" and t not in areas:
                    continue
                ar = 0 if t == "empty" else areas[t]
                tp = 1 if t in pt else 0
                ffull[th] = feat(theme=th, bg_px=153600, frame=1, passes=20, **({} if t == "empty" else {"px1_" + t: ar, "touch_" + t: 5 * tp}))
                fband[th] = feat(theme=th, bg_px=40 * 480, frame=1, passes=3, **({} if t == "empty" else {"px1_" + t: ar // 2, "touch_" + t: 2 * tp}))
            cal = mod.cal_rows(rows, ffull, fband, 0.10)
            w, _ = mod.e2e_fit(cal, [], {c: 1 for c in mod.COLS})
            ana, _, _, _, _, _ = mod.fit(rows, areas)
            sa = 1000.0 / w["w1_text"]
            for i, t in enumerate(TYPES, 1):
                if t in areas:
                    self.assertLess(abs(w["w1_" + t] * sa - ana[i]) / ana[i], 0.10, t)

    def test_group_weighting(self):
        cal, live = syn_fit(n_live=1)
        a, _ = mod.e2e_fit(cal, live, TODAY)
        cal2, live2 = syn_fit(n_live=1, live_shift=30000.0)
        b, _ = mod.e2e_fit(cal2, live2, TODAY)
        self.assertGreater(sum(abs(a[c] - b[c]) for c in SYN_W), 50)
        self.assertGreater(len(cal), 10)

    def test_e2e_refuses_one_live_run(self):
        rows, ffull, fband, flive = syn()
        rows = [r for r in rows if not (r["live"] and r["run"] == "1")]
        with self.assertRaisesRegex(mod.Refused, "run"):
            mod.live_rows(rows, flive, 0.12)

    def test_live_target_is_mean_of_run_means(self):
        rows = [row("t", us, run, live=1) for run, l in enumerate([[100, 100, 400], [100, 100, 400]]) for us in l]
        out = mod.live_rows(rows, {"t": feat(theme="t", bg_px=1000)}, 0.12)
        self.assertAlmostEqual(out[0][2], 200 / mod.US_PER_UNIT)

    def test_e2e_refuses_missing_features(self):
        rows, ffull, fband, flive = syn()
        del ffull["cal-text"]
        with self.assertRaisesRegex(mod.Refused, "cal-text"):
            mod.cal_rows(rows, ffull, fband, 0.10)
        rows, ffull, fband, flive = syn()
        del flive["live1"]
        with self.assertRaisesRegex(mod.Refused, "live1"):
            mod.live_rows(rows, flive, 0.12)

    def test_duplicate_features_theme_refused(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "f.csv"
            head = "theme,frames,bg_px,frame,passes," + ",".join(["px1_" + t for t in TYPES] + ["px2_" + t for t in TYPES] + ["touch_" + t for t in TYPES])
            line = "a,1,1,1,1," + ",".join(["0"] * (3 * len(TYPES)))
            p.write_text("\n".join([head, line, line]) + "\n")
            with self.assertRaisesRegex(mod.Refused, "duplicate"):
                mod.read_features(p)
            p.write_text("\n".join([head, line]) + "\n")
            self.assertEqual(mod.read_features(p)["a"]["bg_px"], 1.0)

    def test_e2e_untouched_keeps_today(self):
        cal, live = syn_fit()
        today = {c: 1234 for c in mod.COLS}
        w, report = mod.e2e_fit(cal, live, today)
        self.assertEqual(w["w1_chart"], 1234)
        self.assertEqual(w["kp_picture"], 1234)
        self.assertTrue(any("w1_chart" in line and "today" in line for line in report))

    def test_e2e_warns_zero_fit(self):
        wz = dict(SYN_W, w2_value=0.0)
        cal, live = syn_fit(w=wz)
        w, report = mod.e2e_fit(cal, live, TODAY)
        self.assertEqual(w["w2_value"], 0)
        warn = [line for line in report if line.startswith("WARNING: fitted to 0 (was nonzero):")]
        self.assertEqual(len(warn), 1)
        self.assertIn("w2_value (today 77)", warn[0])
        self.assertNotIn("w1_chart", warn[0])               # untouched: keeps today's, not zero
        z = mod.zero_fits(cal, live, w, TODAY)
        self.assertEqual(z, [("w2_value", 77)])
        text = mod.render([0] * 16, 1, "d", {"floored": [], "filled": [], "big": 0, "zeroed": z})
        self.assertIn("// fitted to 0 (was nonzero): w2_value (today 77)", text)

    def test_e2e_refuses_overflow(self):
        cal = [("a", [0.001 if c == "w1_text" else 0.0 for c in mod.COLS], 1.0e6)]
        with self.assertRaisesRegex(mod.Refused, "w1_text"):
            mod.e2e_fit(cal, [], TODAY)
        cal = [("a", [0.001 if c == "kp_text" else 0.0 for c in mod.COLS], 1.0e6)]
        w, _ = mod.e2e_fit(cal, [], TODAY)           # fits a uint32
        self.assertEqual(w["kp_text"], 1000000000)
        cal = [("a", [1e-6 if c == "kp_text" else 0.0 for c in mod.COLS], 1.0e6)]
        with self.assertRaisesRegex(mod.Refused, "kp_text"):
            mod.e2e_fit(cal, [], TODAY)

    def test_cal_rows_skip_live(self):
        rows, ffull, fband, flive = syn()
        names = [n for n, _, _ in mod.cal_rows(rows, ffull, fband, 0.10)]
        self.assertFalse(any(n.startswith("live") for n in names))
        rows2 = rows + [row("cal-text", 1, 9, live=1) for _ in range(3)] + [row("cal-text", 1, 8, live=1) for _ in range(3)]
        self.assertEqual(len(mod.cal_rows(rows2, ffull, fband, 0.10)), len(names))
        self.assertTrue(any(n.endswith("rect") or "rect" in n for n in names))

    def test_main_e2e_writes_inc(self):
        with tempfile.TemporaryDirectory() as d:
            themes, csvp = build(d, F=2000, P0=100.0, PT={"text": 70.0})
            rows = mod.load_rows(csvp)
            areas = mod.read_areas(themes)
            fd = Path(d) / "feats"
            fd.mkdir()
            head = "theme,frames,bg_px,frame,passes," + ",".join(["px1_" + t for t in TYPES] + ["px2_" + t for t in TYPES] + ["touch_" + t for t in TYPES])

            def line(th, f):
                return ",".join([th, "1", str(f["bg_px"]), str(f["frame"]), str(f["passes"])] + [str(f["px1_" + t]) for t in TYPES] + [str(f["px2_" + t]) for t in TYPES] + [str(f["touch_" + t]) for t in TYPES])
            full, band = [head], [head]
            for t in ["empty"] + TYPES:
                th = "cal-" + t
                if t != "empty" and t not in areas:
                    continue
                ar = 0 if t == "empty" else areas[t]
                full.append(line(th, feat(bg_px=153600, frame=1, passes=20, **({} if t == "empty" else {"px1_" + t: ar}))))
                band.append(line(th, feat(bg_px=19200, frame=1, passes=3, **({} if t == "empty" else {"px1_" + t: ar // 2}))))
            lf = feat(bg_px=153600, frame=1, passes=30, px1_text=20000)
            (fd / "full.csv").write_text("\n".join(full) + "\n")
            (fd / "band.csv").write_text("\n".join(band) + "\n")
            (fd / "live.csv").write_text("\n".join([head, line("scan", lf)]) + "\n")
            with open(csvp, "a", newline="") as fh:
                pass
            live_csv = Path(d) / "live_probe.csv"
            live_csv.write_text("theme,run,screen,drawn,compose_us,band,ovl,parts,passes,touch,live\n"
                                + "".join("scan,%d,0,1000,%d,0,0,0,30,0,1\n" % (r, 50000 + 10 * r + k) for r in range(2) for k in range(3)))
            out = Path(d) / "w.inc"
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = mod.main([str(csvp), "--areas", str(themes), "--e2e", "--live", str(live_csv), "--features", str(fd), "--out", str(out)])
            self.assertEqual(rc, 0, buf.getvalue())
            self.assertIn("kWeightPass", out.read_text())
            self.assertIn("->", buf.getvalue())


if __name__ == "__main__":
    unittest.main()


def drift(rows, k):
    """rows with every live compose_us scaled by k (a session whose board runs slower or faster)."""
    return [dict(r, compose_us=r["compose_us"] * k) if r["live"] else r for r in rows]


class Relative(unittest.TestCase):
    def test_relative_rows_give_the_ratio_to_the_reference(self):
        rows = [row(th, us, run, live=1) for th, us in (("builtin", 100), ("t", 150)) for run in range(2) for _ in range(3)]
        fl = {"builtin": feat(theme="builtin", bg_px=1000), "t": feat(theme="t", bg_px=3000)}
        rel = mod.relative_rows(rows, fl, 0.12)
        self.assertEqual(len(rel), 1)
        name, xt, xb, r = rel[0]
        self.assertEqual(name, "t")
        self.assertAlmostEqual(r, 1.5)
        self.assertEqual(xt[mod.COLS.index("bg")], 3.0)
        self.assertEqual(xb[mod.COLS.index("bg")], 1.0)

    def test_relative_rows_refuse_without_the_reference(self):
        rows = [row("t", 100, run, live=1) for run in range(2)]
        with self.assertRaisesRegex(mod.Refused, "builtin"):
            mod.relative_rows(rows, {"t": feat(theme="t", bg_px=1)}, 0.12)

    def test_relative_fit_is_blind_to_session_drift(self):
        rows, ffull, fband, flive = syn(n_live=4)
        rows = drift(rows, 1.15)                              # the board ran 15% slower in the live session
        cal = mod.cal_rows(rows, ffull, fband, 0.10)
        rel = mod.relative_rows(rows, flive, 0.12, ref="live0")
        self.assertEqual(len(rel), 3)
        w, report = mod.e2e_fit(cal, [], TODAY, rel=rel)
        for c, v in SYN_W.items():
            self.assertLessEqual(abs(w[c] - v), 1, c)
        self.assertTrue(any(line.startswith("rel group: mean abs error") for line in report))
        self.assertTrue(any(line.startswith("rel live1: board ratio") for line in report))

    def test_relative_rows_from_two_sessions_use_their_own_reference(self):
        rows, ffull, fband, flive = syn(n_live=3)
        a = mod.relative_rows(drift(rows, 1.0), flive, 0.12, ref="live0")
        b = mod.relative_rows(drift(rows, 1.2), flive, 0.12, ref="live0")
        self.assertEqual([round(x[3], 6) for x in a], [round(x[3], 6) for x in b])


class RelativeCli(unittest.TestCase):
    def test_relative_cli_takes_one_live_csv_per_session(self):
        rows, ffull, fband, flive = syn(n_live=4)
        flive = dict(flive)
        flive["builtin"] = flive.pop("live0")
        for r in rows:
            if r["theme"] == "live0":
                r["theme"] = "builtin"

        def write(p, rr):
            with open(p, "w", newline="") as fh:
                wr = csv.DictWriter(fh, fieldnames=list(rr[0].keys()))
                wr.writeheader()
                wr.writerows([dict(r, compose_us=round(r["compose_us"])) if "compose_us" in r else r for r in rr])   # the board logs whole us

        def wfeat(p, fs):
            cols = list(next(iter(fs.values())).keys())
            write(p, [dict(f, theme=n) for n, f in fs.items()]) if cols else None
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            cal = [r for r in rows if not r["live"]]
            s1 = [r for r in rows if r["live"] and r["theme"] in ("builtin", "live1")]
            s2 = drift([r for r in rows if r["live"] and r["theme"] in ("builtin", "live2", "live3")], 1.2)
            write(d / "cal.csv", cal)
            write(d / "s1.csv", s1)
            write(d / "s2.csv", s2)
            (d / "f").mkdir()
            wfeat(d / "f" / "full.csv", ffull)
            wfeat(d / "f" / "band.csv", fband)
            wfeat(d / "f" / "live.csv", flive)
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                rc = mod.main([str(d / "cal.csv"), "--areas", str(d), "--e2e", "--relative", "--live", str(d / "s1.csv"),
                               "--live", str(d / "s2.csv"), "--features", str(d / "f"), "--out", str(d / "w.inc")])
            self.assertEqual(rc, 0, out.getvalue())
            text = out.getvalue()
            for th in ("live1", "live2", "live3"):
                self.assertIn("rel %s: board ratio" % th, text)
            self.assertNotIn("live builtin", text)


class ReviewFixes(unittest.TestCase):
    def test_floor_zeros_restores_today_and_names_them(self):
        w = {c: 5 for c in mod.COLS}
        w["w1_spectrum"] = 0
        w["w2_value"] = 0
        out = mod.floor_zeros(w, [("w1_spectrum", 618), ("w2_value", 1627)])
        self.assertEqual(out["w1_spectrum"], 618)
        self.assertEqual(out["w2_value"], 1627)
        self.assertEqual(out["w1_text"], 5)
        self.assertEqual(w["w1_spectrum"], 0)                 # the input is not changed

    def test_e2e_header_says_units_and_kept_columns(self):
        z = [0] * (len(TYPES) + 1)
        text = mod.render(z, 1, "2026-12-02", {"floored": [], "filled": [], "big": 0, "e2e": True, "kept": ["w1_text", "w2_text"],
                                               "floored_zero": [("w1_spectrum", 618)]}, 1, 1, z, z)
        head = [l for l in text.splitlines() if l.startswith("//")]
        self.assertFalse(any("ns per block pixel" in l or "has the largest" in l for l in head), head)
        self.assertTrue(any("meter units" in l and "0.22 us" in l for l in head), head)
        self.assertTrue(any("kept from the previous file" in l and "w1_text" in l for l in head), head)
        self.assertTrue(any("set back to the previous value" in l and "w1_spectrum (618)" in l for l in head), head)

    def test_zero_warning_counts_a_column_only_the_reference_touches(self):
        x0 = [0.0] * len(mod.COLS)
        xb = list(x0)
        xb[mod.COLS.index("w1_list")] = 5.0
        today = {c: 9 for c in mod.COLS}
        w = dict(today, w1_list=0)
        rel = [("t", list(x0), xb, 1.0)]
        z = mod.zero_fits(mod.rel_as_rows(rel), [], w, today)
        self.assertIn(("w1_list", 9), z)
