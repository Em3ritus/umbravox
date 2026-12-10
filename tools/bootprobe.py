#!/usr/bin/env python3
"""Hardware check for a freshly flashed CYD: boot probe + scan-screen frame timing.

Why this exists: the C5's early-boot PSRAM init can panic depending on the exact
firmware binary (see "Known issue: early-boot PSRAM panic" in docs/design-notes.md), and every build must be gated on a
run of clean resets.  Frame timing catches draw-time regressions that host tests
cannot see.  Reads the serial console only; sends nothing to the board (except with --framelog, below).

    ~/.platformio/penv/bin/python tools/bootprobe.py                 # 12 resets + 20 s of frames
    ~/.platformio/penv/bin/python tools/bootprobe.py --resets 3 --frames 0
    ~/.platformio/penv/bin/python tools/bootprobe.py --port /dev/ttyUSB1
    ~/.platformio/penv/bin/python tools/bootprobe.py --resets 0 --framelog   # v2 build: average and slowest frame

--framelog is the one option that sends to the board: FRAMELOG 1 before the frame window, FRAMELOG 0 after.

Needs pyserial (PlatformIO's python has it).  Close any serial monitor, the
designer's USB page and tools/sdput.py first: the port must be free.
A 2.0 build with an SD theme: a reset that lands inside the theme's load makes the next boot skip it (the load guard) and
run the built-in theme. When the last boot did, one more reset settles the board on the configured theme.
Exit status 0 = every reset booted clean, 1 = a panic or no boot was seen.
"""
import argparse
import re
import statistics
import sys
import time

_ENG = re.compile(r"\[eng\] fr (\d+) sl (\d+) compose (\d+)us xfer (\d+)us maxsl (\d+)us rpm (\d+) "
                  r"diff (\d+)us entry (\d+)ms gap (\d+)ms wifi (\d+) ble (\d+)")

_FV2 = re.compile(r"^\[fv2\] s (-?\d+) d (\d+) c (\d+)$")     # same shape as tools/meterprobe_v2.py


def framelog_stats(text):
    """Mean and slowest compose time over the complete [fv2] lines (a cut-off last line is dropped), or None."""
    lines = text.split("\n")
    if not text.endswith("\n"):
        lines = lines[:-1]
    c = [int(m.group(3)) for m in (_FV2.match(l.rstrip("\r")) for l in lines) if m]
    if not c:
        return None
    return {"frames": len(c), "mean_us": int(round(sum(c) / len(c))), "max_us": max(c)}


def framelog_line(st):
    if not st:
        return "v2 frames 0: none seen (is this the v2 build, ws-c5-35-v2?)"
    return f"v2 frames {st['frames']}: compose mean/slowest {st['mean_us'] / 1000:.1f}/{st['max_us'] / 1000:.1f} ms"


def engine_stats(text):
    """Summary of the native engine's [eng] lines (one per 10 s on a lit screen), or None if there are none.
    rpm is the share of wall time spent rendering, per mille; maxslice_us is the longest single render slice."""
    rows = [tuple(int(x) for x in m.groups()) for m in _ENG.finditer(text)]
    if not rows:
        return None
    col = lambda i: [r[i] for r in rows]
    return {"lines": len(rows), "frames_median": int(statistics.median(col(0))),
            "compose_us_median": int(statistics.median(col(2))), "xfer_us_median": int(statistics.median(col(3))),
            "maxslice_us": max(col(4)), "rpm_median": int(statistics.median(col(5))), "rpm_max": max(col(5)),
            "gap_ms_max": max(col(8))}


_GUARD = re.compile(r"^v2: ([^:\s]+): skipped, a reset happened while loading it", re.M)


def v2_guard_skipped(text):
    """The 2.0 SD theme a boot skipped because the reset before it landed inside its load, or None.
    That boot runs the built-in theme (device/v2dev.cpp load guard); it sets no guard itself, so one more reset recovers."""
    m = _GUARD.search(text)
    return m.group(1) if m else None


def open_port(path):
    try:
        import serial              # imported here so engine_stats() and the tests need no pyserial
    except ImportError:
        sys.exit("pyserial missing: run with ~/.platformio/penv/bin/python")
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = path, 115200, 0.3
    s.dtr = False                      # keep DTR/RTS low; we pulse RTS ourselves
    s.rts = False
    s.open()
    return s


def read_for(s, seconds):
    end = time.time() + seconds
    buf = b""
    while time.time() < end:
        buf += s.read(8192)
    return buf.decode("utf8", "replace")


def reset(s):
    s.rts = True
    time.sleep(0.1)
    s.rts = False


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--port", default="/dev/ttyUSB0")
    ap.add_argument("--resets", type=int, default=12)
    ap.add_argument("--frames", type=int, default=25, help="seconds of frame timing after the resets (0 = skip)")
    ap.add_argument("--boot-wait", type=float, default=5.0, help="seconds to listen after each reset")
    ap.add_argument("--framelog", action="store_true",
                    help="v2 build: send FRAMELOG 1 for the frame window and report average and slowest compose")
    a = ap.parse_args()

    try:
        s = open_port(a.port)
    except Exception as e:             # noqa: BLE001
        sys.exit(f"cannot open {a.port}: {e}")

    bad = 0
    heaps = []
    for i in range(a.resets):
        reset(s)
        t = read_for(s, a.boot_wait)
        panic = "Guru Meditation" in t
        booted = "UMBRAVOX bring-up" in t
        m = re.search(r"reset=\w+ heap=(\d+)KB", t)
        if m:
            heaps.append(int(m.group(1)))
        if panic or not booted:
            bad += 1
        print(f"reset {i + 1:2d}: {'PANIC' if panic else 'clean'}{'' if booted else ' NO BOOT'}")
    if a.resets:
        skipped = v2_guard_skipped(t)
        if skipped:   # the last reset landed in the theme's load: settle, so the frames and the board run the configured theme
            print(f"last boot skipped the 2.0 theme {skipped} (a reset landed inside its load): one more reset to settle")
            reset(s)
            t = read_for(s, max(a.boot_wait, 8.0))
            if v2_guard_skipped(t):
                print(f"WARNING: {skipped} still skipped after the settling reset: the board is on the built-in 2.0 theme")
    if a.resets:
        print(f"{a.resets - bad}/{a.resets} clean boots" + (f"; boot heap {min(heaps)}-{max(heaps)} KB" if heaps else ""))

    if a.frames:
        if a.framelog:
            s.write(b"FRAMELOG 1\n")
        t = read_for(s, a.frames)
        if a.framelog:
            s.write(b"FRAMELOG 0\n")
            print(framelog_line(framelog_stats(t)))
        fr = re.findall(r"\[scan \] draw\s+(\d+) blit\s+(\d+) ms", t)
        theme = re.search(r"theme (\d+) \(([^)]*)\)", t)
        if fr:
            d = sorted(int(x) for x, _ in fr)
            b = sorted(int(y) for _, y in fr)
            print(f"scan frames {len(d)}: draw min/median/max {d[0]}/{d[len(d) // 2]}/{d[-1]} ms, "
                  f"blit {b[0]}/{b[len(b) // 2]}/{b[-1]} ms" + (f"  (theme {theme.group(2)})" if theme else ""))
            print("reference: about 12 ms median on the NM-CYD-C5 scan screen (landscape, pack with an emblem); investigate a rise past ~14 ms")
        eng = engine_stats(t)
        if eng:
            print(f"engine ({eng['lines']} x 10 s): {eng['frames_median']} frames per 10 s, render share median/max "
                  f"{eng['rpm_median'] / 10:.1f}%/{eng['rpm_max'] / 10:.1f}% of wall time, compose {eng['compose_us_median'] / 1000:.0f} ms and "
                  f"transfer {eng['xfer_us_median'] / 1000:.0f} ms per 10 s (medians), longest slice {eng['maxslice_us'] / 1000:.1f} ms, "
                  f"worst loop gap {eng['gap_ms_max']} ms")
        elif not fr:
            print("no scan-screen or engine frame lines seen: the screen was dark (it blanks shortly after boot) or not on the scan screen")
        if eng and eng["lines"] < 3:
            print("note: fewer than 3 engine lines, so this is mostly the boot transient, not a steady-state frame time; "
                  "keep the screen awake by touching it during the probe, or read draw_avg and fps from perf.csv")
    s.close()
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
