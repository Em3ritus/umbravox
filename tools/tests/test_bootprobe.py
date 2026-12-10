import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location("bootprobe", Path(__file__).resolve().parents[1] / "bootprobe.py")
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)

# The engine prints this every 10 s (device/main.cpp). rpm is the share of wall time spent rendering, per mille.
LOG = """[eng] fr 410 sl 1640 compose 91000us xfer 120000us maxsl 3100us rpm 210 diff 800us entry 14ms gap 22ms wifi 40 ble 3
[touch] maxgap 52ms deadline-misses 19 dropped 0
[mem] internal 52872 min 48172 largest 34804 dma 36956 psram 3178912 loop-stack 3612 bytes
[eng] fr 420 sl 1700 compose 99000us xfer 130000us maxsl 5200us rpm 250 diff 900us entry 20ms gap 61ms wifi 55 ble 1
[eng] fr 400 sl 1600 compose 95000us xfer 125000us maxsl 4100us rpm 230 diff 850us entry 15ms gap 30ms wifi 52 ble 2
"""


class EngineStatsTests(unittest.TestCase):
    def test_summarises_the_engine_lines(self):
        s = mod.engine_stats(LOG)
        self.assertEqual(s["lines"], 3)
        self.assertEqual(s["frames_median"], 410)
        self.assertEqual(s["rpm_median"], 230)
        self.assertEqual(s["rpm_max"], 250)
        self.assertEqual(s["maxslice_us"], 5200)
        self.assertEqual(s["gap_ms_max"], 61)
        self.assertEqual(s["compose_us_median"], 95000)

    def test_none_when_the_screen_was_dark_or_the_build_is_not_the_engine(self):
        self.assertIsNone(mod.engine_stats("[scan ] draw 12 blit 3 ms\nnothing else\n"))

    def test_torn_line_is_ignored(self):
        s = mod.engine_stats(LOG + "[eng] fr 41")
        self.assertEqual(s["lines"], 3)


FV2 = """[frm] d 16768 p 16768 us 12000 gap 5 a 1
[fv2] s 0 d 16768 c 11611
[eng] fr 410 sl 1640 compose 91000us xfer 120000us maxsl 3100us rpm 210 diff 800us entry 14ms gap 22ms wifi 40 ble 3
[fv2] s 0 d 100 c 9000
[fv2] s 1 d 200 c 16000
"""


class FrameLogTests(unittest.TestCase):
    def test_mean_and_slowest_compose(self):
        s = mod.framelog_stats(FV2)
        self.assertEqual(s, {"frames": 3, "mean_us": 12204, "max_us": 16000})
        self.assertEqual(mod.framelog_line(s), "v2 frames 3: compose mean/slowest 12.2/16.0 ms")

    def test_none_says_none(self):
        self.assertIsNone(mod.framelog_stats("[frm] d 1 p 1 us 5 gap 1 a 1\n"))
        self.assertEqual(mod.framelog_line(None), "v2 frames 0: none seen (is this the v2 build, ws-c5-35-v2?)")

    def test_torn_last_line_dropped(self):
        self.assertEqual(mod.framelog_stats(FV2 + "[fv2] s 0 d 1 c 99999")["frames"], 3)

    def test_mixed_text_leaves_engine_stats_alone(self):
        self.assertEqual(mod.engine_stats(FV2)["lines"], 1)
        self.assertEqual(mod.engine_stats(FV2)["compose_us_median"], 91000)


if __name__ == "__main__":
    unittest.main()


# A reset inside the 2.0 SD theme's load (device ~3-4.3 s after a reset) sets the load guard, so the next boot skips the
# theme and runs the built-in one (device/v2dev.cpp). bootprobe resets every 5 s, so its last boot can be such a boot.
class GuardSkipTests(unittest.TestCase):
    def test_names_the_theme_a_guard_skipped(self):
        t = ('0000002358 INFO boot: reset=UNKNOWN heap=55KB psram=3037KB free\n'
             'v2: alert-video: skipped, a reset happened while loading it\n'
             '0000002982 WARN v2: alert-video: skipped, a reset happened while loading it\n')
        self.assertEqual(mod.v2_guard_skipped(t), "alert-video")

    def test_none_when_the_theme_loaded_or_only_a_v1_pack_was_skipped(self):
        self.assertIsNone(mod.v2_guard_skipped('v2: alert-video: loaded "ALERT VIDEO"\n'))
        self.assertIsNone(mod.v2_guard_skipped('0000002779 WARN theme: alert-fx: skipped, a reset happened while loading it\n'))
