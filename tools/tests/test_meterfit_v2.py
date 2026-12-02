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

    def test_checked_in_file_is_what_render_writes_with_x2_equal_to_x1(self):
        real = (ROOT / "ui" / "v2" / "meter_weights.inc").read_text()
        w = [int(x) for x in re.search(r"kWeight\[B_TOUCHPAD \+ 1\] = \{([^}]*)\}", real).group(1).split(",")]
        self.assertEqual(self.x2_of(real), w)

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


if __name__ == "__main__":
    unittest.main()
