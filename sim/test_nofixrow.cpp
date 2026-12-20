// Host test for device/nofixrow.h: the bytes of nofix.csv (Wi-Fi rows seen
// without a GPS fix), its header and its #anchor lines. Golden strings.
#include "../device/nofixrow.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
static void check(const char* what, bool ok) {
    printf(ok ? "  ok   %s\n" : "  FAIL %s\n", what);
    if (!ok) fails++;
}

int main() {
    char buf[256];
    const uint8_t m[6] = {0x02, 0x00, 0x00, 0x00, 0x00, 0x01};
    printf("rows:\n");
    {
        const int n = nofixrow::row(buf, sizeof buf, m, "TESTNET-A", "[WPA2-PSK-CCMP][ESS]", 4, -88, 1000, 2000, 7);
        check("plain SSID", strcmp(buf, "02:00:00:00:00:01,\"TESTNET-A\",[WPA2-PSK-CCMP][ESS],4,2427,-88,1000,2000,7\n") == 0);
        check("length returned", n == (int)strlen(buf));
    }
    nofixrow::row(buf, sizeof buf, m, "a,\"b\"", "[ESS]", 1, -50, 1, 2, 3);
    check("quoted SSID", strcmp(buf, "02:00:00:00:00:01,\"a,\"\"b\"\"\",[ESS],1,2412,-50,1,2,3\n") == 0);
    nofixrow::row(buf, sizeof buf, m, "", "[ESS]", 1, -50, 1, 2, 3);
    check("empty SSID", strcmp(buf, "02:00:00:00:00:01,\"\",[ESS],1,2412,-50,1,2,3\n") == 0);
    nofixrow::row(buf, sizeof buf, m, "X", "[ESS]", 36, -60, 5, 6, 1);
    check("channel 36 is 5180", strstr(buf, ",36,5180,-60,") != nullptr);
    nofixrow::row(buf, sizeof buf, m, "X", "[ESS]", 1, -60, 4294967295u, 4294967295u, 4294967295u);
    check("unsigned ms", strcmp(buf, "02:00:00:00:00:01,\"X\",[ESS],1,2412,-60,4294967295,4294967295,4294967295\n") == 0);
    {
        const int n = nofixrow::row(buf, sizeof buf, m, "X", "[ESS]", 1, -60, 1, 2, 3);
        check("one byte short -> 0", nofixrow::row(buf, n, m, "X", "[ESS]", 1, -60, 1, 2, 3) == 0);
        check("exact fit (n+1) works", nofixrow::row(buf, n + 1, m, "X", "[ESS]", 1, -60, 1, 2, 3) == n);
    }
    printf("header and anchor:\n");
    {
        const char* want = "#umbravox-nofix,v1,boot=12\nMAC,SSID,AuthMode,Channel,Frequency,RSSI,first_ms,last_ms,boot\n";
        const int n = nofixrow::header(buf, sizeof buf, 12);
        check("header bytes", strcmp(buf, want) == 0 && n == (int)strlen(want));
        check("header one short -> 0", nofixrow::header(buf, n, 12) == 0);
    }
    {
        const int n = nofixrow::anchor(buf, sizeof buf, 3, 5000, 1767225600u, nofixrow::GNSS);
        check("anchor gnss", strcmp(buf, "#anchor,3,5000,1767225600,gnss\n") == 0 && n == (int)strlen(buf));
        nofixrow::anchor(buf, sizeof buf, 3, 5000, 4294967295u, nofixrow::RUNE);
        check("anchor rune", strcmp(buf, "#anchor,3,5000,4294967295,rune\n") == 0);
        check("anchor one short -> 0", nofixrow::anchor(buf, n, 3, 5000, 1767225600u, nofixrow::GNSS) == 0);
    }
    printf("loudest:\n");
    {
        int8_t h[28];
        for (int i = 0; i < 28; i++) h[i] = 100;
        check("histN 0 -> last", nofixrow::loudest(h, 0, 28, -77) == -77);
        h[0] = -80; h[1] = -60; h[2] = -90;
        check("partial ring ignores unwritten slots", nofixrow::loudest(h, 3, 28, -95) == -60);
        for (int i = 0; i < 28; i++) h[i] = -70;
        h[27] = -41;
        check("full ring, histN 255", nofixrow::loudest(h, 255, 28, -99) == -41);
        check("last louder than ring", nofixrow::loudest(h, 255, 28, -30) == -30);
    }
    printf(fails ? "\n%d FAILED\n" : "\nall passed\n", fails);
    return fails ? 1 : 0;
}
