// Host test for device/savehold.h: when the timed SD saves wait for a HIGH alert, and that they never wait long.
#include "../device/savehold.h"
#include <cstdio>
static int fails = 0, checks = 0;
static void check(const char* m, bool ok) { ++checks; printf("  %s %s\n", ok ? "ok  " : "FAIL", m); fails += !ok; }
using savehold::Gate; using savehold::HOLD_MS; using savehold::OPEN_MS;
int main() {
    { Gate g; g.update(1000, false, 0); check("no HIGH alert: saves go on", !g.held(1000)); }
    { Gate g; g.update(1000, true, 0); check("a new HIGH alert holds them", g.held(1000) && g.held(1000 + HOLD_MS - 1)); check("the hold ends by the clock, with no further update", !g.held(1000 + HOLD_MS)); }
    { Gate g; g.update(1000, true, 0); g.update(2000, false, 0); check("the alert dismissed: the hold ends at once", !g.held(2000)); }
    { Gate g; g.update(9000, true, HOLD_MS); check("an alert already old does not hold", !g.held(9000)); }
    { Gate g; g.update(9000, true, HOLD_MS - 500); check("one seen late holds only for the rest", g.held(9000) && g.held(9499) && !g.held(9500)); }
    { Gate g; int open = 0, run = 0, longest = 0, held = 0;   // a new HIGH alert every 700 ms for a minute
      for (uint32_t t = 0; t < 60000; t += 10) { g.update(t, true, t % 700); if (g.held(t)) { ++held; run += 10; if (run > longest) longest = run; } else { run = 0; open += 10; } }
      check("alerts one after another: they do hold", held > 0); check("... never longer than HOLD_MS at a time", longest <= (int)HOLD_MS); check("... and the card gets its turns", open >= 60000 / (int)(HOLD_MS + OPEN_MS) * (int)OPEN_MS - (int)OPEN_MS); }
    { Gate g; const uint32_t t = 0xFFFFFFFFu - 1000; g.update(t, true, 0); check("across the clock's wrap", g.held(t + 2000) && !g.held(t + HOLD_MS)); }
    printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
