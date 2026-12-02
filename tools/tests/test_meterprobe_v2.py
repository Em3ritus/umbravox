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
        self.assertEqual(mod.csv_rows("cal-text", 2, frames(3, 153600, 1)), [["cal-text", 2, 3, 153600, 40000, 0, 0]])

    def test_band_rows_say_so(self):
        self.assertEqual(mod.csv_rows("cal-text", 2, frames(3, 19200, 1), band=(40, 296)), [["cal-text", 2, 3, 19200, 40000, 40, 296]])

    def test_header_has_band_columns(self):
        import tempfile, csv
        with tempfile.TemporaryDirectory() as d:
            mod.save(d + "/c.csv", [])
            self.assertEqual(next(csv.reader(open(d + "/c.csv"))), ["theme", "run", "screen", "drawn", "compose_us", "band", "ovl"])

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
    def make(self, d, typ, rect):
        import json
        f = Path(d) / ("cal-" + typ)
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
                     "V2REDRAW 1 32 287 100 159": "v2redraw: on 32 287 100 159", "V2REDRAW 0": "v2redraw: off", "FRAMELOG 0": "framelog: off"}.get(last)
                return iter([r] if r else [])
        sd = FakeSd(log)
        sd.pack_files = lambda p: ("cal-x", [("/themes/cal-x/theme.json", b"")])
        with mock.patch.object(mod, "reopen", lambda sd_, port, old: old), mock.patch.object(mod, "collect", lambda l, s: []), \
                mock.patch.object(mod, "diag", lambda l: ""):
            mod.measure(sd, "/dev/null", mod.Session(Link(log)), "cal-x", 0, True, band=(32, 287, 100, 159))
        self.assertIn("V2REDRAW 1 32 287 100 159", log)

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
