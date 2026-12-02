import importlib.util
from pathlib import Path
import unittest
from unittest import mock

spec = importlib.util.spec_from_file_location("meterprobe_v2", Path(__file__).resolve().parents[1] / "meterprobe_v2.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

LOG = """[frm] d 153600 p 153600 us 98000 gap 0 a -1
[fv2] s 0 d 153600 c 42000
[eng] fr 410 sl 1640 compose 91000us
noise [fv2] s 0 d 1 c 1
[fv2] s 0 d 153600 c 43000
[fv2] s 0 d 16768 c 11611
[fv2] s 0 d 15"""


def frames(s, d, n=5, c=40000):
    return [{"screen": s, "drawn": d, "compose_us": c + i} for i in range(n)]


class ParseTests(unittest.TestCase):
    def test_only_complete_fv2_rows(self):
        self.assertEqual(mod.parse_fv2(LOG), [
            {"screen": 0, "drawn": 153600, "compose_us": 42000},
            {"screen": 0, "drawn": 153600, "compose_us": 43000},
            {"screen": 0, "drawn": 16768, "compose_us": 11611},
        ])

    def test_trailing_complete_line_counts(self):
        self.assertEqual(len(mod.parse_fv2("[fv2] s 3 d 4 c 5\n")), 1)

    def test_no_text(self):
        self.assertEqual(mod.parse_fv2(""), [])


class JudgeTests(unittest.TestCase):
    def test_good_run(self):
        ok, why = mod.judge(frames(3, 153600), expect_screen=3, redraw=True)
        self.assertTrue(ok, why)

    def test_wrong_screen_is_fallback(self):       # the board refused the theme and showed the built-in (scan = 0)
        ok, why = mod.judge(frames(0, 153600), expect_screen=3, redraw=True)
        self.assertFalse(ok)
        self.assertIn("fallback", why)

    def test_one_stray_screen_is_fallback(self):
        ok, why = mod.judge(frames(3, 153600) + frames(0, 153600, 1), expect_screen=3, redraw=True)
        self.assertFalse(ok)
        self.assertIn("fallback", why)

    def test_partial_frames_under_redraw_are_refused(self):
        ok, why = mod.judge(frames(3, 16768), expect_screen=3, redraw=True)
        self.assertFalse(ok)
        self.assertIn("V2REDRAW", why)

    def test_threshold_is_90_percent(self):
        self.assertTrue(mod.judge(frames(3, int(153600 * 0.9)), 3, True)[0])
        self.assertFalse(mod.judge(frames(3, int(153600 * 0.9) - 1), 3, True)[0])

    def test_one_stray_partial_frame_does_not_spoil_a_redraw_run(self):
        self.assertTrue(mod.judge(frames(3, 153600, 9) + frames(3, 16768, 1), 3, True)[0])

    def test_partial_frames_are_fine_without_redraw(self):
        self.assertTrue(mod.judge(frames(3, 16768), 3, False)[0])

    def test_no_frames(self):
        ok, why = mod.judge([], 3, True)
        self.assertFalse(ok)
        self.assertIn("no frames", why)


class CsvTests(unittest.TestCase):
    def test_rows(self):
        self.assertEqual(mod.csv_rows("cal-text", 2, frames(3, 153600, 1)), [["cal-text", 2, 3, 153600, 40000, 0, 0, 0, 0, 0, 0]])

    def test_band_rows_say_so(self):
        self.assertEqual(mod.csv_rows("cal-text", 2, frames(3, 19200, 1), band=(40, 296)), [["cal-text", 2, 3, 19200, 40000, 40, 296, 0, 0, 0, 0]])

    def test_rect_rows_carry_parts_passes_touch(self):
        self.assertEqual(mod.csv_rows("cal-text", 1, frames(3, 6000, 1), band=(16, 100), parts=8, counts=(128, 64)),
                         [["cal-text", 1, 3, 6000, 40000, 16, 100, 8, 128, 64, 0]])

    def test_live_rows_marked(self):
        self.assertEqual(mod.csv_rows("train-1", 1, frames(0, 5, 1), live=True)[0][-1], 1)
        self.assertEqual(mod.csv_rows("train-1", 1, frames(0, 5, 1))[0][-1], 0)
        self.assertIn("live", mod.CSV_HEAD)
        out, _ = mod.record([], "train-1", 1, frames(3, 153600, 1), 3, False, live=True)
        self.assertEqual(out[0][-1], 1)

    def test_old_csv_reads_live_0(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "o.csv"
            p.write_text("theme,run,screen,drawn,compose_us,band,ovl\ncal-text,1,3,5,6,0,0\n")
            self.assertEqual(mod.load_csv(p)[0]["live"], 0)
            mod.save(str(p), [["a", 1, 0, 5, 6, 0, 0, 0, 0, 0, 1]])
            self.assertEqual(mod.load_csv(p)[0]["live"], 1)

    def test_header_has_band_columns(self):
        import tempfile, csv
        with tempfile.TemporaryDirectory() as d:
            mod.save(d + "/c.csv", [])
            self.assertEqual(next(csv.reader(open(d + "/c.csv"))), ["theme", "run", "screen", "drawn", "compose_us", "band", "ovl", "parts", "passes", "touch", "live"])

    def test_band_run_is_judged_against_its_own_size(self):
        self.assertTrue(mod.judge(frames(3, 19200), 3, True, min_px=int(0.9 * 19200))[0])
        self.assertFalse(mod.judge(frames(3, 1000), 3, True, min_px=int(0.9 * 19200))[0])

    def test_band_run_with_full_panel_frames_is_refused(self):     # old firmware: the band command repaints everything
        ok, why = mod.judge(frames(3, 153600), 3, True, min_px=int(0.9 * 19200))
        self.assertFalse(ok)
        self.assertIn("full", why)

    def test_only_accepted_runs_are_recorded(self):
        out, skipped = mod.record([], "cal-text", 1, frames(0, 153600), 3, True)
        self.assertEqual(out, [])
        self.assertEqual(len(skipped), 1)
        self.assertIn("cal-text", skipped[0])
        out, skipped = mod.record(out, "cal-text", 2, frames(3, 153600, 2), 3, True)
        self.assertEqual(len(out), 2)
        self.assertEqual(skipped, [])


class BandTests(unittest.TestCase):
    """band_for(folder): (y0, y1 inclusive, rows, block px inside the band) through the middle of the cal theme's block."""
    def make(self, d, typ, rect, suffix=""):
        import json
        f = Path(d) / ("cal-" + typ + suffix)
        (f / "screens").mkdir(parents=True)
        (f / "theme.json").write_text(json.dumps({"start": "scan"}))
        blocks = [{"type": typ, "rect": rect}, {"type": "group", "rect": [436, 276, 44, 44]}] if typ != "empty" else [{"type": "group", "rect": [436, 276, 44, 44]}]
        (f / "screens" / "scan.json").write_text(json.dumps({"engine": "scan", "blocks": blocks}))
        return f

    def test_tall_block_gets_a_quarter_screen_band_through_its_middle(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(mod.band_for(self.make(d, "radar", [188, 56, 209, 209])), (120, 199, 80, 209 * 80))

    def test_short_block_gets_half_its_height(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            # text 296x14 at y 57: 7 rows through its middle, so the block has more rows than the band (two sizes of it)
            y0, y1, rows, ovl = mod.band_for(self.make(d, "text", [16, 57, 296, 14]))
            self.assertEqual((rows, y1 - y0 + 1, ovl), (7, 7, 296 * 7))
            self.assertTrue(57 <= y0 and y1 < 71)

    def test_band_stays_on_the_panel(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            y0, y1, rows, ovl = mod.band_for(self.make(d, "chart", [8, 290, 464, 100]))
            self.assertTrue(0 <= y0 <= y1 <= 319)

    def test_text_like_band_is_cut_on_the_ink_and_overlap_is_the_inks(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            f = self.make(d, "button", [100, 40, 120, 44])           # a 44 high box round 14 rows of ink
            y0, y1, rows, ovl = mod.band_for(f, ink=(111, 55, 100, 14))
            self.assertEqual((rows, ovl), (7, 100 * 7))              # half the ink's height: two sizes of the ink
            self.assertTrue(55 <= y0 and y1 < 69)

    def test_ink_rect_is_read_from_v2_areas_output(self):
        out = "screen x engine - s 0\nbg 153600\ntype text area 900\nink text 16 60 100 9\ntype group area 1936\n"
        self.assertEqual(mod.parse_ink(out, "text"), (16, 60, 100, 9))
        self.assertIsNone(mod.parse_ink(out, "group"))

    def test_empty_is_a_quarter_screen_band_with_no_block(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(mod.band_for(self.make(d, "empty", None)), (120, 199, 80, 0))


class LostRectTests(unittest.TestCase):
    """A rect run whose frames are the band's full-width rows (the board lost the rect) must not be recorded."""
    RECT = (120, 199, 188, 396)            # rows 120..199: strips 112..207 = 96 rows; 209 columns
    BAND = (120, 199, 80, 0)

    def rec(self, drawn, parts=8):
        return mod.record([], "cal-radar", 1, frames(3, drawn), 3, True, band=self.BAND, parts=parts, counts=(48, 48), cols=209)

    def test_full_width_rows_of_the_band_are_a_lost_rect(self):
        out, skipped = self.rec(96 * 480)                    # 46080 px: above the lower bound, below PANEL_PX // 2
        self.assertEqual(out, [])
        self.assertEqual(len(skipped), 1)
        self.assertIn("lost", skipped[0])

    def test_the_rects_strip_rounded_area_is_accepted(self):
        out, skipped = self.rec(96 * 209)
        self.assertEqual((len(out), skipped), (5, []))
        self.assertEqual(out[0][7:], [8, 48, 48, 0])

    def test_a_band_run_is_not_judged_as_a_rect(self):
        out, skipped = mod.record([], "cal-radar", 1, frames(3, 80 * 480), 3, True, band=self.BAND)
        self.assertEqual((len(out), skipped), (5, []))


class PassTests(unittest.TestCase):
    def test_full_width_rows_one_pass_per_strip(self):
        self.assertEqual(mod.pass_counts(144, 175, 0, 479, 0, None), (2, 0))
        self.assertEqual(mod.pass_counts(0, 319, 0, 479, 0, None), (20, 0))

    def test_rect_regions_and_touch(self):
        box = (200, 0, 100, 320)
        self.assertEqual(mod.pass_counts(32, 287, 210, 269, 1, box), (16, 16))
        self.assertEqual(mod.pass_counts(32, 287, 210, 269, 8, box), (128, 128))

    def test_touch_counts_only_regions_and_strips_over_the_box(self):
        # box x 100..139, y 32..63: 2 strips; regions of columns 100..259 split in 4 of 40: only the first meets the box
        self.assertEqual(mod.pass_counts(0, 127, 100, 259, 4, (100, 32, 40, 32)), (32, 2))
        self.assertEqual(mod.pass_counts(0, 127, 100, 259, 4, (140, 32, 40, 32)), (32, 2))    # half-open: the second only

    def test_unaligned_rows_round_out_to_strips(self):
        self.assertEqual(mod.pass_counts(120, 199, 0, 479, 0, None), (6, 0))     # strips 112..207

    def test_band_row_touch_counts_strips_over_the_box(self):
        self.assertEqual(mod.pass_counts(144, 175, 0, 479, 0, (16, 150, 100, 5)), (2, 1))


class RectTests(unittest.TestCase):
    """rect_for(folder): (y0, y1, x0, x1) inclusive."""
    make = BandTests.make

    def make_with(self, d, typ, rect, extra=()):
        import json
        f = self.make(d, typ, rect)
        sc = f / "screens" / "scan.json"
        j = json.loads(sc.read_text())
        j["blocks"] += list(extra)
        sc.write_text(json.dumps(j))
        return f

    def test_empty_is_columns_120_to_359_on_the_bands_rows(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(mod.rect_for(self.make(d, "empty", None)), (120, 199, 120, 359))

    def test_a_full_width_block_gets_at_most_240_columns_centred(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            y0, y1, x0, x1 = mod.rect_for(self.make(d, "chart", [0, 56, 480, 200]))
            self.assertEqual((x0, x1), (120, 359))
            self.assertLessEqual(x1 - x0 + 1, 240)

    def test_a_narrow_block_keeps_its_box_columns(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(mod.rect_for(self.make(d, "radar", [188, 56, 209, 209]))[2:], (188, 396))

    def test_a_block_partly_off_the_panel_is_clipped(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            x0, x1 = mod.rect_for(self.make(d, "radar", [400, 56, 209, 209]))[2:]
            self.assertEqual((x0, x1), (400, 479))

    def test_under_16_columns_is_refused(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(SystemExit):
                mod.rect_for(self.make(d, "radar", [470, 56, 209, 209]))

    def test_another_blocks_box_over_the_rect_is_refused(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            f = self.make_with(d, "radar", [188, 56, 209, 209], [{"type": "text", "rect": [300, 150, 50, 10]}])
            with self.assertRaises(SystemExit) as cm:
                mod.rect_for(f)
            self.assertIn("overlaps", str(cm.exception))

    def test_the_tap_hook_group_over_the_rect_is_refused(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            f = self.make(d, "chart", [300, 250, 180, 70])      # rows reach the hook at 436,276: its box is in the rect
            with self.assertRaises(SystemExit):
                mod.rect_for(f)

    def test_a_block_beside_the_rect_is_fine(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            f = self.make_with(d, "radar", [188, 56, 209, 209], [{"type": "text", "rect": [0, 150, 100, 10]}])
            self.assertEqual(mod.rect_for(f)[2:], (188, 396))

    def test_text_touches_on_the_box_while_ovl_is_the_inks(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            f = self.make(d, "text", [16, 40, 296, 44])          # a 44 high box round 14 rows of ink
            ink = (20, 55, 100, 14)
            rect = mod.rect_for(f, ink)                           # columns of the box (centred 240): 44..283
            self.assertEqual(rect[2:], (44, 283))
            self.assertEqual(mod.rect_ovl(f, rect, ink), 76 * 7)  # the ink's pixels in the rect: ink cols 44..119, 7 rows through its middle
            self.assertEqual(mod.pass_counts(*rect, 1, mod.measured_box(f)), (2, 2))
            far = (300, 55, 12, 14)                               # ink outside the rect's columns: no ink pixel in it, the box still touches
            self.assertEqual(mod.rect_ovl(f, rect, far), 0)
            self.assertEqual(mod.pass_counts(*rect, 1, mod.measured_box(f)), (2, 2))


class CalTypeTests(unittest.TestCase):
    make = BandTests.make

    def test_folder_name_to_type(self):
        self.assertEqual([mod.cal_type(n) for n in ("cal-value", "cal-value-x2", "cal-empty", "cal-touchpad")], ["value", "value", "empty", "touchpad"])

    def test_x2_folder_has_its_band_box_rect_and_annotation(self):
        import tempfile, csv
        with tempfile.TemporaryDirectory() as d, mock.patch.object(mod, "ink_rect", lambda f: None):
            f = self.make(d, "value", [40, 140, 120, 24], "-x2")
            self.assertEqual(mod.band_for(f)[:3], (140 + 12 - 6, 140 + 12 - 6 + 11, 12))
            self.assertEqual(mod.measured_box(f), (40, 140, 120, 24))
            self.assertEqual(mod.rect_for(f)[2:], (40, 159))
            plan = mod.cal_plan(Path(d), "cal-value-x2", 3, False)
            self.assertEqual([p[5] for p in plan], [0, 0, 1, 8])
            old = Path(d) / "old.csv"
            old.write_text("theme,run,screen,drawn,compose_us,band,ovl\ncal-value-x2,1,3,153600,50000,0,0\n")
            out = Path(d) / "new.csv"
            self.assertEqual(mod.main(["--annotate", str(old), "--themes", d, "--out", str(out)]), 0)
            r = list(csv.DictReader(open(out)))[0]
            self.assertEqual((r["passes"], r["touch"]), ("20", "3"))


class PlanTests(unittest.TestCase):
    make = BandTests.make

    def test_full_band_then_rects_at_1_and_8_and_rect_only(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d, mock.patch.object(mod, "ink_rect", lambda f: None):
            self.make(d, "radar", [188, 56, 209, 209])
            plan = mod.cal_plan(Path(d), "cal-radar", 3, False)
            self.assertEqual([(p[3] is not None, p[4] is not None, p[5]) for p in plan], [(False, False, 0), (True, False, 0), (True, True, 1), (True, True, 8)])
            self.assertEqual(plan[0][6], (20, 14))
            self.assertEqual(plan[3][4], (120, 199, 188, 396))
            self.assertEqual(plan[3][6], (6 * 8, 6 * 8))
            self.assertEqual([p[5] for p in mod.cal_plan(Path(d), "cal-radar", 3, True)], [1, 8])


class AnnotateTests(unittest.TestCase):
    make = BandTests.make

    def setUp(self):
        p = mock.patch.object(mod, "ink_rect", lambda f: None)       # v2_areas wants a full format-2 theme: the cal radar/empty need no ink
        p.start()
        self.addCleanup(p.stop)

    def themes(self, d):
        self.make(d, "empty", None)
        self.make(d, "radar", [188, 56, 209, 209])

    def test_adds_parts_passes_touch_to_band_and_full_rows(self):
        import tempfile, csv
        with tempfile.TemporaryDirectory() as d:
            self.themes(d)
            old = Path(d) / "old.csv"
            old.write_text("theme,run,screen,drawn,compose_us,band,ovl\n"
                           "cal-radar,1,3,153600,50000,0,0\ncal-radar,1,3,16720,20000,80,16720\ncal-empty,1,3,153600,40000,0,0\nbuiltin,1,0,5,6,0,0\n")
            out = Path(d) / "new.csv"
            self.assertEqual(mod.main(["--annotate", str(old), "--themes", d, "--out", str(out)]), 0)
            rows = list(csv.DictReader(open(out)))
            self.assertEqual(list(rows[0]), mod.CSV_HEAD)
            got = [(r["theme"], r["band"], r["parts"], r["passes"], r["touch"]) for r in rows]
            # full: 20 strips, the radar's box 56..264 (rows 48..271 = 14 strips); band 120..199: strips 112..207 = 6, all inside the box
            self.assertEqual(got, [("cal-radar", "0", "0", "20", "14"), ("cal-radar", "80", "0", "6", "6"),
                                   ("cal-empty", "0", "0", "20", "0"), ("builtin", "0", "0", "0", "0")])

    def test_a_band_of_another_size_is_refused(self):
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            self.themes(d)
            old = Path(d) / "old.csv"
            old.write_text("theme,run,screen,drawn,compose_us,band,ovl\ncal-radar,1,3,100,5,40,100\n")
            with self.assertRaises(SystemExit):
                mod.main(["--annotate", str(old), "--themes", d, "--out", str(Path(d) / "o.csv")])


class ExpectedScreenTests(unittest.TestCase):
    def test_router_enum(self):
        e = mod.router_screens()
        self.assertEqual((e["scan"], e["domain"], e["detail"], e["files"]), (0, 1, 9, 10))

    def test_theme_start_screen(self):
        root = Path(__file__).resolve().parents[2] / "ui" / "v2" / "builtin"
        self.assertEqual(mod.expected_screen(root), 0)


class ValidateTests(unittest.TestCase):
    def test_summary(self):
        s = mod.summarise({"builtin": [{"compose_us": 10000}] * 2, "example": [{"compose_us": 12000}], "standin": [{"compose_us": 11000}]})
        self.assertEqual(s["builtin"], (10000.0, 100.0))
        self.assertEqual(s["example"], (12000.0, 120.0))
        self.assertEqual(s["standin"], (11000.0, 110.0))


class LivePlanTests(unittest.TestCase):
    def setUp(self):
        p = mock.patch.object(mod, "expected_screen", lambda f: 7)
        p.start()
        self.addCleanup(p.stop)

    def test_live_plan(self):
        a, b = Path("/x/train-1"), Path("/x/train-2")
        plan = mod.live_plan([a, b])
        self.assertEqual([(n, p) for n, p, *_ in plan], [("builtin", None), ("train-1", a), ("train-2", b)])
        self.assertEqual(plan[1][2:], (7, None, None, 0, (0, 0)))

    def test_validate_runs(self):
        import argparse
        ns = argparse.Namespace(validate=True, live=None, runs=2, example="/e", themes="/t")
        plan, runs, redraw, live = mod.plan_for(ns, 2)
        self.assertEqual((runs, redraw, live), (2, False, True))
        self.assertEqual([n for n, *_ in plan], ["builtin", "example", "standin"])
        ns.live, ns.validate = ["/x/train-1"], False
        plan, runs, redraw, live = mod.plan_for(ns, 2)
        self.assertEqual((runs, redraw, live, [n for n, *_ in plan]), (2, False, True, ["builtin", "train-1"]))


BOOT = '0000000100 INFO boot: umbravox build Dec  2 2026 00:00:00, ESP32-C5 rev1\n'
OLD = BOOT + '0000004100 INFO v2: cal-count: loaded "CAL COUNT"\n0000090000 INFO sd: ok\n'
OK = OLD + BOOT + '0000001200 INFO sd: ok\n0000001900 INFO v2: cal-count: loaded "CAL COUNT"\n0000050000 INFO mem: fine\n'
REFUSED = OLD + BOOT + '0000001200 INFO sd: ok\n0000001800 WARN v2: cal-count: screen "scan": block 3: taps need 44x44\n'
STALE = OLD + BOOT + '0000001200 INFO sd: ok\n'      # an earlier boot loaded it; this boot logged no v2 event at all


class LoadedTests(unittest.TestCase):
    def test_success_this_boot(self):
        self.assertTrue(mod.theme_loaded(OK, "cal-count")[0])

    def test_refusal_this_boot_beats_an_old_success(self):
        ok, why = mod.theme_loaded(REFUSED, "cal-count")
        self.assertFalse(ok)
        self.assertIn("fallback", why)

    def test_an_earlier_boots_success_is_not_proof(self):
        self.assertFalse(mod.theme_loaded(STALE, "cal-count")[0])

    def test_other_folder(self):
        self.assertFalse(mod.theme_loaded(OK, "cal-radar")[0])

    def test_truncated_dump_is_not_proof(self):       # diag() gives None when END never came; the older boot holds a success
        self.assertFalse(mod.theme_loaded(None, "cal-count")[0])

    def test_last_segment_without_its_boot_line_is_not_proof(self):
        cut = '0000090000 INFO sd: ok\n0000004100 INFO v2: cal-count: loaded "CAL COUNT"\n'   # the dump lost the boot line
        self.assertFalse(mod.theme_loaded(cut, "cal-count")[0])

    def test_success_before_the_boot_line_is_not_this_boots(self):
        self.assertFalse(mod.theme_loaded(OLD + BOOT, "cal-count")[0])

    def test_diag_waits_for_a_full_dump_and_reports_a_truncated_one(self):
        class L:
            def send(self, l): pass
            def lines(self, t):
                self.t = t
                return iter(["=== DIAG BEGIN ===", "0000000100 INFO boot: umbravox build x"])
        l = L()
        self.assertIsNone(mod.diag(l))
        self.assertGreater(l.t, 131072 * 10 / 115200)          # longer than the wire needs for 128 KiB
        self.assertAlmostEqual(mod.diag_timeout(115200), 19.1, places=1)

    def test_empty(self):
        self.assertFalse(mod.theme_loaded("", "cal-count")[0])

    def test_scan_start_theme_refused_is_skipped_though_screen_and_coverage_look_right(self):
        out, skipped = mod.record([], "cal-count", 1, frames(0, 153600), 0, True, mod.theme_loaded(REFUSED, "cal-count"))
        self.assertEqual(out, [])
        self.assertEqual(len(skipped), 1)

    def test_scan_start_theme_loaded_is_kept(self):
        out, skipped = mod.record([], "cal-count", 1, frames(0, 153600), 0, True, mod.theme_loaded(OK, "cal-count"))
        self.assertEqual(len(out), 5)
        self.assertEqual(skipped, [])


class FakeLink:
    def __init__(self, log, fail_on=None):
        self.log, self.fail_on = log, fail_on

    def send(self, line):
        self.log.append(line)
        if self.fail_on and line.startswith(self.fail_on):
            raise OSError("port gone")

    def lines(self, timeout):
        last = self.log[-1] if self.log else ""
        reply = {"V2REDRAW 0": "v2redraw: off", "FRAMELOG 0": "framelog: off"}.get(last)
        return iter([reply] if reply else [])

    def expect(self, want, timeout):
        return want


class FakeSd:
    def __init__(self, log):
        self.log = log

    def put_all(self, link, files):
        link.send("PUT " + files[0][0])
        return True

    def select_file(self, folder):
        return ("/themes/v2.txt", folder.encode())


class CleanupTests(unittest.TestCase):
    def run_cleanup(self, state, fail_on=None):
        log = []
        link = FakeLink(log, fail_on)
        files = [("/themes/cal-x/theme.json", b"")]
        mod.cleanup(FakeSd(log), "/dev/null", mod.Session(link), "cal-x", files, state)
        return log

    def test_order_after_a_failure_mid_run(self):
        log = self.run_cleanup({"installed": True, "selected": True, "framelog": True, "redraw": True})
        self.assertEqual(log[:3], ["V2REDRAW 0", "FRAMELOG 0", "SDDEL /themes/v2.txt"])
        self.assertEqual(log[3], "SDDEL /themes/cal-x/theme.json")
        self.assertEqual(log[-1], "SDRMDIR cal-x")

    def test_only_what_was_done_is_undone(self):
        log = self.run_cleanup({"installed": True})
        self.assertNotIn("V2REDRAW 0", log)
        self.assertNotIn("FRAMELOG 0", log)
        self.assertIn("SDDEL /themes/v2.txt", log)

    def test_a_failing_step_does_not_stop_the_rest_and_never_raises(self):
        log = self.run_cleanup({"installed": True, "selected": True, "framelog": True, "redraw": True}, fail_on="FRAMELOG 0")
        self.assertIn("SDDEL /themes/v2.txt", log)
        self.assertEqual(log[-1], "SDRMDIR cal-x")

    def test_measure_sends_the_demo_rows_after_framelog_and_before_redraw(self):
        log = []
        class Link(FakeLink):
            def lines(self, timeout):
                last = self.log[-1] if self.log else ""
                r = {"FRAMELOG 1": "framelog: on (x)", "OMENSDEMO": "omensdemo: 9 fake rows", "MESHDEMO": "meshdemo: 3 fake nodes",
                     "V2REDRAW 1": "v2redraw: on", "V2REDRAW 0": "v2redraw: off", "FRAMELOG 0": "framelog: off"}.get(last)
                return iter([r] if r else [])
        sd = FakeSd(log)
        sd.pack_files = lambda p: ("cal-x", [("/themes/cal-x/theme.json", b"")])
        with mock.patch.object(mod, "reopen", lambda sd_, port, old: old), mock.patch.object(mod, "collect", lambda l, s: []), \
                mock.patch.object(mod, "diag", lambda l: ""):
            mod.measure(sd, "/dev/null", mod.Session(Link(log)), "cal-x", 0, True)
        i = [log.index(x) for x in ("FRAMELOG 1", "OMENSDEMO", "MESHDEMO", "V2REDRAW 1")]
        self.assertEqual(i, sorted(i))

    def test_band_redraw_command_format(self):
        log = []
        class Link(FakeLink):
            def lines(self, timeout):
                last = self.log[-1] if self.log else ""
                r = {"FRAMELOG 1": "framelog: on (x)", "OMENSDEMO": "omensdemo: 9 fake rows", "MESHDEMO": "meshdemo: 3 fake nodes",
                     "V2REDRAW 1 120 199": "v2redraw: on 120 199", "V2REDRAW 0": "v2redraw: off", "FRAMELOG 0": "framelog: off"}.get(last)
                return iter([r] if r else [])
        sd = FakeSd(log)
        sd.pack_files = lambda p: ("cal-x", [("/themes/cal-x/theme.json", b"")])
        with mock.patch.object(mod, "reopen", lambda sd_, port, old: old), mock.patch.object(mod, "collect", lambda l, s: []), \
                mock.patch.object(mod, "diag", lambda l: ""):
            mod.measure(sd, "/dev/null", mod.Session(Link(log)), "cal-x", 0, True, band=(120, 199))
        self.assertIn("V2REDRAW 1 120 199", log)
        self.assertNotIn("V2REDRAW 1", log)

    def test_rect_redraw_command_format(self):    # (y0, y1, x0, x1): one column region, echoed with all four
        log = []
        class Link(FakeLink):
            def lines(self, timeout):
                last = self.log[-1] if self.log else ""
                r = {"FRAMELOG 1": "framelog: on (x)", "OMENSDEMO": "omensdemo: 9 fake rows", "MESHDEMO": "meshdemo: 3 fake nodes",
                     "V2REDRAW 1 32 287 100 159": "v2redraw: on 32 287 100 159 1", "V2REDRAW 0": "v2redraw: off", "FRAMELOG 0": "framelog: off"}.get(last)
                return iter([r] if r else [])
        sd = FakeSd(log)
        sd.pack_files = lambda p: ("cal-x", [("/themes/cal-x/theme.json", b"")])
        with mock.patch.object(mod, "reopen", lambda sd_, port, old: old), mock.patch.object(mod, "collect", lambda l, s: []), \
                mock.patch.object(mod, "diag", lambda l: ""):
            mod.measure(sd, "/dev/null", mod.Session(Link(log)), "cal-x", 0, True, band=(32, 287, 100, 159))
        self.assertIn("V2REDRAW 1 32 287 100 159", log)

    def test_rect_parts_command_and_echo(self):    # n equal column regions: "V2REDRAW 1 y0 y1 x0 x1 8", echoed with n
        log = []
        class Link(FakeLink):
            def lines(self, timeout):
                last = self.log[-1] if self.log else ""
                r = {"FRAMELOG 1": "framelog: on (x)", "OMENSDEMO": "omensdemo: 9 fake rows", "MESHDEMO": "meshdemo: 3 fake nodes",
                     "V2REDRAW 1 32 287 100 259 8": "v2redraw: on 32 287 100 259 8", "V2REDRAW 0": "v2redraw: off", "FRAMELOG 0": "framelog: off"}.get(last)
                return iter([r] if r else [])
        sd = FakeSd(log)
        sd.pack_files = lambda p: ("cal-x", [("/themes/cal-x/theme.json", b"")])
        with mock.patch.object(mod, "reopen", lambda sd_, port, old: old), mock.patch.object(mod, "collect", lambda l, s: []), \
                mock.patch.object(mod, "diag", lambda l: ""):
            mod.measure(sd, "/dev/null", mod.Session(Link(log)), "cal-x", 0, True, band=(32, 287, 100, 259), parts=8)
            self.assertIn("V2REDRAW 1 32 287 100 259 8", log)
            log2 = []
            with self.assertRaises(SystemExit):        # an echo without n (a firmware without parts) is refused
                class Old(Link):
                    def lines(self, timeout):
                        last = self.log[-1] if self.log else ""
                        return iter(["v2redraw: on 32 287 100 259"] if last.startswith("V2REDRAW 1") else
                                    {"FRAMELOG 1": ["framelog: on (x)"], "OMENSDEMO": ["omensdemo: 9 x"], "MESHDEMO": ["meshdemo: 3 x"]}.get(last, []))
                mod.measure(sd, "/dev/null", mod.Session(Old(log2)), "cal-x", 0, True, band=(32, 287, 100, 259), parts=8)

    def test_band_run_refused_when_the_reply_does_not_echo_the_band(self):    # old firmware: "v2redraw: on" for any V2REDRAW 1 line
        log = []
        class Link(FakeLink):
            def lines(self, timeout):
                last = self.log[-1] if self.log else ""
                r = {"FRAMELOG 1": "framelog: on (x)", "OMENSDEMO": "omensdemo: 9 fake rows", "MESHDEMO": "meshdemo: 3 fake nodes",
                     "V2REDRAW 1 120 199": "v2redraw: on", "V2REDRAW 0": "v2redraw: off", "FRAMELOG 0": "framelog: off"}.get(last)
                return iter([r] if r else [])
        sd = FakeSd(log)
        sd.pack_files = lambda p: ("cal-x", [("/themes/cal-x/theme.json", b"")])
        with mock.patch.object(mod, "reopen", lambda sd_, port, old: old), mock.patch.object(mod, "collect", lambda l, s: []), \
                mock.patch.object(mod, "diag", lambda l: ""):
            with self.assertRaises(SystemExit):
                mod.measure(sd, "/dev/null", mod.Session(Link(log)), "cal-x", 0, True, band=(120, 199))

    def sweep_run(self, folder, band, parts, echo_sweep=True):
        log = []
        class Link(FakeLink):
            def lines(self, timeout):
                last = self.log[-1] if self.log else ""
                r = {"FRAMELOG 1": "framelog: on (x)", "OMENSDEMO": "omensdemo: 9 fake rows", "MESHDEMO": "meshdemo: 3 fake nodes",
                     "V2SWEEP 0": "v2sweep: off" if echo_sweep else "", "V2SWEEP 1": "v2sweep: on",
                     "V2REDRAW 1": "v2redraw: on", "V2REDRAW 1 120 199": "v2redraw: on 120 199",
                     "V2REDRAW 1 32 287 100 259 8": "v2redraw: on 32 287 100 259 8", "V2REDRAW 0": "v2redraw: off",
                     "FRAMELOG 0": "framelog: off"}.get(last)
                return iter([r] if r else [])
        sd = FakeSd(log)
        sd.pack_files = lambda p: (folder, [("/themes/%s/theme.json" % folder, b"")])
        err = None
        with mock.patch.object(mod, "reopen", lambda sd_, port, old: old), mock.patch.object(mod, "collect", lambda l, s: []), \
                mock.patch.object(mod, "diag", lambda l: ""):
            try:
                mod.measure(sd, "/dev/null", mod.Session(Link(log)), "themes/" + folder, 0, True, band=band, parts=parts)
            except SystemExit as e:
                err = e
        return log, err

    def test_radar_rect_run_freezes_the_sweep_around_the_redraw(self):
        log, err = self.sweep_run("cal-radar", (32, 287, 100, 259), 8)
        self.assertIsNone(err)
        i = [log.index(x) for x in ("OMENSDEMO", "MESHDEMO", "V2SWEEP 0", "V2REDRAW 1 32 287 100 259 8")]
        self.assertEqual(i, sorted(i))
        self.assertGreater(log.index("V2SWEEP 1"), log.index("V2REDRAW 1 32 287 100 259 8"))

    def test_other_runs_send_no_sweep_command(self):
        for folder, band, parts in (("cal-text", (32, 287, 100, 259), 8), ("cal-radar", (120, 199), None), ("cal-radar", None, None)):
            log, err = self.sweep_run(folder, band, parts)
            self.assertIsNone(err)
            self.assertFalse([x for x in log if x.startswith("V2SWEEP")], (folder, band))

    def test_radar_rect_run_is_skipped_without_the_sweep_echo(self):
        log, err = self.sweep_run("cal-radar", (32, 287, 100, 259), 8, echo_sweep=False)
        self.assertIn("V2SWEEP got no reply", str(err))
        self.assertFalse([x for x in log if x.startswith("V2REDRAW 1")])

    def test_a_missing_demo_reply_raises_and_cleans_up(self):
        log = []
        class Link(FakeLink):
            def lines(self, timeout):
                last = self.log[-1] if self.log else ""
                return iter(["framelog: on" if last == "FRAMELOG 1" else "framelog: off" if last == "FRAMELOG 0" else ""])
        sd = FakeSd(log)
        sd.pack_files = lambda p: ("cal-x", [("/themes/cal-x/theme.json", b"")])
        with mock.patch.object(mod, "reopen", lambda sd_, port, old: old), self.assertRaises(SystemExit) as cm:
            mod.measure(sd, "/dev/null", mod.Session(Link(log)), "cal-x", 0, True)
        self.assertIn("OMENSDEMO", str(cm.exception))
        self.assertEqual(log.count("OMENSDEMO"), 1)       # additive command: never resent
        self.assertIn("SDDEL /themes/v2.txt", log)

    def test_rmdir_arguments_have_no_themes_prefix_and_only_existing_subdirs(self):
        log = []
        files = [("/themes/cal-x/art/a.art", b""), ("/themes/cal-x/screens/scan.json", b""), ("/themes/cal-x/theme.json", b"")]
        mod.remove(FakeSd(log), FakeLink(log), "cal-x", files)
        self.assertEqual([l for l in log if l.startswith("SDRMDIR")], ["SDRMDIR cal-x/art", "SDRMDIR cal-x/screens", "SDRMDIR cal-x"])

    def test_a_refused_rmdir_is_reported(self):
        class Err(FakeLink):
            def expect(self, want, timeout):
                return "ERR path not allowed"
        import io, contextlib
        buf = io.StringIO()
        with contextlib.redirect_stderr(buf):
            mod.remove(FakeSd([]), Err([]), "cal-x", [("/themes/cal-x/theme.json", b"")])
        self.assertIn("SDRMDIR cal-x -> ERR path not allowed", buf.getvalue())

    def test_command_resends_once_when_the_first_gets_no_reply(self):
        class Late(FakeLink):
            def lines(self, timeout):
                return iter(["framelog: on (x)"] if self.log.count("FRAMELOG 1") == 2 else [])
        log = []
        self.assertTrue(mod.command(Late(log), "FRAMELOG 1", "framelog: on"))
        self.assertEqual(log, ["FRAMELOG 1", "FRAMELOG 1"])
        log2 = []
        self.assertFalse(mod.command(FakeLink(log2), "FRAMELOG 1", "framelog: on"))
        self.assertEqual(len(log2), 2)

    def test_measure_cleans_up_and_keeps_the_original_error(self):
        log = []
        sd = FakeSd(log)
        sd.pack_files = lambda p: ("cal-x", [("/themes/cal-x/theme.json", b"")])
        sd.put_all = lambda link, files: False          # the install fails
        with self.assertRaises(SystemExit) as cm:
            mod.measure(sd, "/dev/null", mod.Session(FakeLink(log)), "cal-x", 1, True)
        self.assertIn("could not install", str(cm.exception))
        self.assertIn("SDDEL /themes/v2.txt", log)
        self.assertIn("SDRMDIR cal-x", log)


if __name__ == "__main__":
    unittest.main()
