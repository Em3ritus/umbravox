// Host test: tapping an alert dismisses it, and it stays dismissed while the SAME threat keeps being re-detected;
// a different threat or name, or the alert ending, brings alerts back.
// Build: make -C sim test_alert_gate
#include "../ui/alert_gate.h"
#include <cstdio>
static int fails = 0;
static void expect(bool c, const char* m) { if (!c) { ++fails; printf("  FAIL %s\n", m); } else printf("  ok   %s\n", m); }
int main() {
    alertgate::Gate g;
    expect(g.shows(true, 3, "CAM-01"), "a fresh alert shows");
    expect(!g.shows(false, 0, ""), "no alert, nothing to show");
    g.dismiss(3, "CAM-01");
    expect(!g.shows(true, 3, "CAM-01"), "dismissed: the same alert re-detected stays hidden");
    expect(!g.shows(true, 3, "CAM-01"), "...and keeps staying hidden");
    expect(g.shows(true, 4, "CAM-01"), "a different threat shows again");
    g.dismiss(4, "CAM-01");
    expect(g.shows(true, 4, "CAM-02"), "a different name shows again");
    g.dismiss(4, "CAM-02"); (void)g.shows(false, 0, "");
    expect(g.shows(true, 4, "CAM-02"), "once the alert has ended, the same alert later shows again");
    // alerts-v2 Task 5 fix: the device's loop order (device/main.cpp). Each pass starts from a fresh State, dispatches
    // touch BEFORE it fills in the alert (the State is empty there), snapshots (projects Scan), then dispatches touch
    // again. A tap taken in the second dispatch must keep the alert hidden on the next passes.
    {
        alertgate::Latch L;
        const alertgate::Alert none{}, on{true, 1, true, "B4:1E:52"};
        bool shown = false;
        for (int pass = 0; pass < 3; ++pass) { (void)L.takeover(); shown = L.frame(on); (void)L.takeover(); }
        expect(shown && L.takeover() == 2 && L.conf == 0, "device loop: the alert shows (a HIGH one: the whole-screen target)");
        L.dismiss();                       // the tap, in the second dispatch (the State is filled there)
        int seen = 0;
        for (int pass = 0; pass < 5; ++pass) { (void)L.takeover(); seen += L.frame(on); (void)L.takeover(); }
        expect(seen == 0, "device loop: after a tap the alert stays hidden over the next 5 passes (first dispatch sees an empty State)");
        // The same tap taken in the FIRST dispatch (empty State): it must dismiss the alert on screen, not an empty one.
        alertgate::Latch M;
        for (int pass = 0; pass < 2; ++pass) { (void)M.takeover(); (void)M.frame(on); (void)M.takeover(); }
        M.dismiss();
        int seen2 = 0;
        for (int pass = 0; pass < 5; ++pass) { (void)M.takeover(); seen2 += M.frame(on); (void)M.takeover(); }
        expect(seen2 == 0, "device loop: a tap in the first dispatch (empty State) dismisses the alert on screen");
        // Ending the alert still lets the same one show again (the gate's rule), and a new one shows.
        for (int pass = 0; pass < 2; ++pass) { (void)L.takeover(); (void)L.frame(none); (void)L.takeover(); }
        expect(L.frame(on), "device loop: once the alert has ended, the same alert later shows again");
    }
    printf(fails ? "FAILED\n" : "PASSED\n"); return fails ? 1 : 0;
}
