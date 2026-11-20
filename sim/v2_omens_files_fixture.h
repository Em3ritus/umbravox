// The Omens and Files states stage 4b draws and tests (plan Tasks 3, 6, 7): built from omens_fixture.h and
// files_fixture.h, one function per screen, one enum value per state. Scenes point at function-local statics, so a
// scene is valid for the life of the program and the next call for the same state rewrites the same storage.
#pragma once
#include "omens_fixture.h"
#include "files_fixture.h"
#include <cstring>
#include <string>

namespace v2omf {

// Omens: the list with 3 rows (total 3); 3 rows of a total of 9 (the v1 fixture); a test row first; no alerts; no alerts
// at level OFF; the detail on page 1 and 2 of a long text; a detail of one page.
enum OmensState { O_LIST3, O_TOTAL9, O_TEST_FIRST, O_EMPTY, O_EMPTY_OFF, O_DETAIL_P1, O_DETAIL_P2, O_DETAIL_ONE, O_N };
inline const char* omensName(OmensState s) {
    static const char* const k[O_N] = {"list3", "total9", "test_first", "empty", "empty_off", "detail_p1", "detail_p2", "detail_one"};
    return s < O_N ? k[s] : "";
}
// The long detail text: 14 lines at 38 columns (two pages of 8 lines); lines of 38 and more characters wrap, a space break
// is taken when there is one.
inline const char* longDetail() {
    return "FLOCK-CAM / HIGH\nWIFI BSSID\nAA:BB:CC:DD:EE:FF\n"
           "REASON: SSID PATTERN MATCHES A KNOWN CAMERA FAMILY AND THE BSSID PREFIX MATCHES ITS VENDOR\n"
           "VENDOR: EXAMPLE REGISTRANT LTD\nPREFIX: AA:BB:CC (MA-L)\nXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX\n"
           "Vendor is registrant, not product proof.";
}
inline const char* shortDetail() { return "TEST ALERT\nSIMULATED - NO RF\nNo device identity or vendor.\nNot exported as a detection."; }

// The list offset an Omens state shows (the scene has none; the device's State::omenScroll): 3 for total9, else 0.
inline int omensOffset(OmensState st) { return st == O_TOTAL9 ? 3 : 0; }

inline omnr::OmenScene omens(OmensState st, uint8_t theme = 0, uint32_t now = 5000) {
    static omnr::OmenRow testRows[3] = {
        { "TEST ALERT", "SIMULATED", 2, 3, false, true, "7" },
        { "FLOCK-CAM",  "camera-7",  2, 42, true,  false, "6" },
        { "AIRTAG",     "",          1, 300, false, false, "5" },
    };
    omnr::OmenScene s = omnfix::demo(theme, st == O_EMPTY || st == O_EMPTY_OFF, now);
    static char keys[3][4] = {"3", "2", "1"};
    static omnr::OmenRow rows3[3];
    for (int i = 0; i < 3; ++i) { rows3[i] = omnfix::ROWS[i]; rows3[i].key = keys[i]; }
    switch (st) {
    case O_LIST3: s.rows = rows3; s.nRows = 3; s.total = 3; break;
    case O_TOTAL9: s.rows = rows3; s.nRows = 3; s.total = 9; break;
    case O_TEST_FIRST: s.rows = testRows; s.nRows = 3; s.total = 7; break;
    case O_EMPTY: s.rows = nullptr; s.nRows = 0; s.total = 0; break;
    case O_EMPTY_OFF: s.rows = nullptr; s.nRows = 0; s.total = 0; s.level = 3; break;
    case O_DETAIL_P1: s.rows = rows3; s.nRows = 3; s.total = 3; s.detail = longDetail(); s.detailPage = 0; break;
    case O_DETAIL_P2: s.rows = rows3; s.nRows = 3; s.total = 3; s.detail = longDetail(); s.detailPage = 1; break;
    case O_DETAIL_ONE: s.rows = rows3; s.nRows = 3; s.total = 3; s.detail = shortDetail(); s.detailPage = 0; break;
    default: break;
    }
    return s;
}

// Files: the list of 3 (row 0 the logging session, row 1 selected); nothing selected; the active row selected (DELETE
// shows IN USE); 9 files at offset 6 (scrollbar, NEXT disabled); DELETED; FAILED; PARTIAL; no card; no logs; the
// confirm with a 64-character name.
enum FilesState { F_LIST3, F_NO_SEL, F_ACTIVE_SEL, F_NINE_AT_6, F_DELETED, F_FAILED, F_PARTIAL, F_NO_CARD, F_NO_LOGS, F_CONFIRM64, F_N };
inline const char* filesName(FilesState s) {
    static const char* const k[F_N] = {"list3", "no_sel", "active_sel", "nine_at_6", "deleted", "failed", "partial", "no_card", "no_logs", "confirm64"};
    return s < F_N ? k[s] : "";
}
// A 64-character relative path, as the card gives the longest one (64 characters, longer than the 63 a stored name keeps).
inline const char* longName() { return "umbravox/sessions/WD-20260127-144500-clients-probes-part-1/x.csv"; }

inline flsr::FilesScene files(FilesState st, uint8_t theme = 0, uint32_t now = 5000) {
    static const flsr::FileRowV rows[3] = {
        { "umbravox/sessions/WD-20260127-153012.csv", "1.2M", true  },
        { "umbravox/captures/WD-20260127-144500.pcap", "820K", false },
        { "WD-20260126-2201.csv", "3.4M", false },
    };
    flsr::FilesScene s = flsfix::demo(theme, now);
    s.rows = rows; s.nRows = 3; s.total = 3; s.firstIndex = 0; s.sel = 1; s.deletable = true;
    s.status = "820K"; s.statusInk = pal::BRIGHT;
    switch (st) {
    case F_LIST3: break;
    case F_NO_SEL: s.sel = -1; s.deletable = false; s.status = "TAP A FILE"; s.statusInk = pal::DIM; break;
    case F_ACTIVE_SEL: s.sel = 0; s.deletable = false; s.status = "IN USE"; s.statusInk = pal::AMBER; break;
    case F_NINE_AT_6: s.total = 9; s.firstIndex = 6; s.sel = -1; s.deletable = false; s.status = "TAP A FILE"; s.statusInk = pal::DIM; break;
    case F_DELETED: s.sel = -1; s.deletable = false; s.status = "DELETED"; s.statusInk = pal::GREEN; break;
    case F_FAILED: s.sel = -1; s.deletable = false; s.status = "FAILED"; s.statusInk = pal::RED; break;
    case F_PARTIAL: s.status = "LIST INCOMPLETE"; s.statusInk = pal::AMBER; break;
    case F_NO_CARD: s.card = false; s.rows = nullptr; s.nRows = 0; s.total = 0; s.sel = -1; s.deletable = false; s.status = ""; break;
    case F_NO_LOGS: s.card = true; s.rows = nullptr; s.nRows = 0; s.total = 0; s.sel = -1; s.deletable = false; s.status = ""; break;
    case F_CONFIRM64: s.confirm = true; s.confirmName = longName(); s.confirmSize = "820K"; break;
    default: break;
    }
    return s;
}

// Engine screens for the touch tests (Task 5), v1 Waveshare geometry: Omens' list (on_tap open) and its bar, then the
// detail (para, its page value, unframed < > and BACK): two button pairs, one per mode. Files' list (on_tap select) and
// bar (< > REFRESH DELETE), hidden in the confirm, which shows YES / NO over the bar.
inline std::string omensTouchBlocks() {
    const std::string L = ",\"when\":\"!omens.detail\"}", D = ",\"when\":\"omens.detail\"}";
    return "{\"type\":\"list\",\"rect\":[8,84,464,132],\"source\":\"omens.rows\",\"row_h\":44,\"on_tap\":\"open\",\"rows\":"
           "[{\"kind\":\"text\",\"rect\":[7,1,300,7],\"field\":\"omen\"}]" + L +
           ",{\"type\":\"button\",\"rect\":[8,224,44,44],\"label\":\"<\",\"on_tap\":\"page:prev\"" + L +
           ",{\"type\":\"button\",\"rect\":[428,224,44,44],\"label\":\">\",\"on_tap\":\"page:next\"" + L +
           ",{\"type\":\"button\",\"rect\":[56,224,368,44],\"label\":\"TEST ALERT\",\"on_tap\":\"alert.test\"" + L +
           ",{\"type\":\"para\",\"rect\":[8,76,464,148],\"source\":\"omens.detail\",\"scale\":2,\"text_x\":4,\"line_h\":18,\"lines\":8" + D +
           ",{\"type\":\"value\",\"rect\":[200,250,80,10],\"source\":\"omens.detail_page\"" + D +
           ",{\"type\":\"button\",\"rect\":[8,224,44,44],\"label\":\"<\",\"on_tap\":\"page:prev\"" + D +
           ",{\"type\":\"button\",\"rect\":[428,224,44,44],\"label\":\">\",\"on_tap\":\"page:next\"" + D +
           ",{\"type\":\"button\",\"rect\":[56,224,368,44],\"label\":\"BACK TO OMENS\",\"on_tap\":\"alert.close\"" + D;
}
inline std::string filesTouchBlocks() {
    const std::string L = ",\"when\":\"!files.confirm\"}", C = ",\"when\":\"files.confirm\"}";
    return "{\"type\":\"list\",\"rect\":[8,52,464,172],\"source\":\"files.rows\",\"row_h\":44,\"on_tap\":\"select\",\"rows\":"
           "[{\"kind\":\"text\",\"rect\":[6,7,400,7],\"field\":\"title\"}]" + L +
           ",{\"type\":\"button\",\"rect\":[8,224,44,44],\"label\":\"<\",\"on_tap\":\"page:prev\"" + L +
           ",{\"type\":\"button\",\"rect\":[56,224,44,44],\"label\":\">\",\"on_tap\":\"page:next\"" + L +
           ",{\"type\":\"button\",\"rect\":[104,224,276,44],\"label\":\"REFRESH\",\"on_tap\":\"files.refresh\"" + L +
           ",{\"type\":\"button\",\"rect\":[384,224,88,44],\"label\":\"DELETE\",\"on_tap\":\"files.delete\"" + L +
           ",{\"type\":\"button\",\"rect\":[8,224,228,44],\"label\":\"YES\",\"on_tap\":\"files.yes\"" + C +
           ",{\"type\":\"button\",\"rect\":[244,224,228,44],\"label\":\"NO\",\"on_tap\":\"files.no\"" + C;
}

}  // namespace v2omf
