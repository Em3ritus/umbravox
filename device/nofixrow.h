// nofix.csv: Wi-Fi rows seen while the GNSS had no fix. Pure (csv.h only), so
// the bytes are pinned on the host (sim/test_nofixrow.cpp). Rune places the
// rows in time at import, using the #anchor lines (a ms-since-boot to UTC pair).
//
// Same rule as wiglerow.h: snprintf into the caller's buffer, return the
// length (newline included) or 0 -- never a truncated line.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include "csv.h"

namespace nofixrow {

enum From : uint8_t { GNSS, RUNE };

inline int row(char* buf, int cap, const uint8_t* mac6, const char* ssidRaw,
               const char* authStr, int chan, int rssi, uint32_t firstMs,
               uint32_t lastMs, uint32_t boot) {
    char mac[20], ssid[48];
    csv::mac(mac, mac6);
    csv::quote(ssidRaw, ssid, sizeof ssid);
    const int n = snprintf(buf, (size_t)cap, "%s,%s,%s,%u,%d,%d,%lu,%lu,%lu\n",
                           mac, ssid, authStr, (unsigned)chan, csv::freqMhz(chan), rssi,
                           (unsigned long)firstMs, (unsigned long)lastMs, (unsigned long)boot);
    return (n > 0 && n < cap) ? n : 0;
}

// Loudest of the last reading and the history ring. The ring is written at
// hist[histN % histCap] and histN saturates at 255, so the first
// min(histN, histCap) slots are the valid ones.
inline int loudest(const int8_t* hist, uint8_t histN, int histCap, int8_t last) {
    int best = last;
    const int n = histN < histCap ? histN : histCap;
    for (int i = 0; i < n; i++) if (hist[i] > best) best = hist[i];
    return best;
}

inline int header(char* buf, int cap, uint32_t boot) {
    const int n = snprintf(buf, (size_t)cap,
                           "#umbravox-nofix,v1,boot=%lu\n"
                           "MAC,SSID,AuthMode,Channel,Frequency,RSSI,first_ms,last_ms,boot\n",
                           (unsigned long)boot);
    return (n > 0 && n < cap) ? n : 0;
}

inline int anchor(char* buf, int cap, uint32_t boot, uint32_t ms, uint32_t utc, From from) {
    const int n = snprintf(buf, (size_t)cap, "#anchor,%lu,%lu,%lu,%s\n",
                           (unsigned long)boot, (unsigned long)ms, (unsigned long)utc,
                           from == GNSS ? "gnss" : "rune");
    return (n > 0 && n < cap) ? n : 0;
}

} // namespace nofixrow
