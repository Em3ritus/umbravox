// Host test for the node's status LED (device/node_led.h): which state a node is in, and
// the brightness each state's pattern gives over time.
#include "../device/node_led.h"
#include <stdio.h>

static int fails = 0;
static void check(const char* what, bool ok) {
    printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what);
    if (!ok) fails++;
}

using namespace nodeled;

int main() {
    printf("classify:\n");
    check("unassigned -> Lost, even with a fresh ack", classify(false, true, 0, true, 9000, 10000) == State::Lost);
    check("assigned, no Core -> Struggling", classify(true, false, 0, true, 9000, 10000) == State::Struggling);
    check("Core, no failures, ack 1000 ms ago -> Ok", classify(true, true, 0, true, 9000, 10000) == State::Ok);
    check("ack exactly 5000 ms ago -> Ok", classify(true, true, 0, true, 5000, 10000) == State::Ok);
    check("ack 5001 ms ago -> Struggling", classify(true, true, 0, true, 4999, 10000) == State::Struggling);
    check("failStreak 1 with a fresh ack -> Struggling", classify(true, true, 1, true, 9000, 10000) == State::Struggling);
    check("never acked (fresh boot) -> Struggling", classify(true, true, 0, false, 0, 1000) == State::Struggling);
    check("ack before the millis wrap, now after -> Ok",
          classify(true, true, 0, true, 0xFFFFF000u, 0x00000100u) == State::Ok);

    printf("level Ok (slow pulse, 3000 ms):\n");
    check("0 -> 0", level(State::Ok, 0) == 0);
    check("750 -> 63", level(State::Ok, 750) == 63);
    check("1500 -> 255", level(State::Ok, 1500) == 255);
    check("2250 -> 63 (falling)", level(State::Ok, 2250) == 63);
    check("3000 -> 0", level(State::Ok, 3000) == 0);
    check("4500 -> 255", level(State::Ok, 4500) == 255);

    printf("level Struggling (3 flickers, 1600 ms):\n");
    check("0 -> 255", level(State::Struggling, 0) == 255);
    check("99 -> 255", level(State::Struggling, 99) == 255);
    check("100 -> 0", level(State::Struggling, 100) == 0);
    check("250 -> 255", level(State::Struggling, 250) == 255);
    check("450 -> 255", level(State::Struggling, 450) == 255);
    check("500 -> 0", level(State::Struggling, 500) == 0);
    check("1599 -> 0", level(State::Struggling, 1599) == 0);
    check("1600 -> 255", level(State::Struggling, 1600) == 255);

    printf("level Lost (1 s on, 1 s off):\n");
    check("0 -> 255", level(State::Lost, 0) == 255);
    check("999 -> 255", level(State::Lost, 999) == 255);
    check("1000 -> 0", level(State::Lost, 1000) == 0);
    check("2000 -> 255", level(State::Lost, 2000) == 255);

    printf("Ticker (each pattern starts from its beginning, Review Focus 4):\n");
    {
        Ticker t;   // first tick 700 ms after boot, unassigned: a full 1 s on, not a 300 ms blip
        check("boot at 700 in Lost -> on", t.step(State::Lost, 700) == 255);
        check("1699 -> still on (full first second)", t.step(State::Lost, 1699) == 255);
        check("1700 -> off", t.step(State::Lost, 1700) == 0);
        // Joining mid-blink: the pulse starts from dark, not partway up
        check("enter Ok at 2100 -> 0 (pulse from dark)", t.step(State::Ok, 2100) == 0);
        check("Ok 1500 ms later -> 255", t.step(State::Ok, 3600) == 255);
        check("enter Struggling at 3650 -> first flicker on", t.step(State::Struggling, 3650) == 255);
        check("same state keeps its phase (3750 -> off)", t.step(State::Struggling, 3750) == 0);
    }
    {
        Ticker t;   // the anchor survives the millis wrap
        t.step(State::Lost, 0xFFFFFF00u);
        check("Lost across the wrap: 0x100 is 512 ms in -> on", t.step(State::Lost, 0x00000100u) == 255);
    }

    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails ? 1 : 0;
}
