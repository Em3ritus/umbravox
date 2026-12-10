#include <new>
#include "ble_bridge.h"
#include "active_discovery.h"
static int discoveryRequested=-1;
static int dwellRequested=-1;
static unsigned consoleDwell=220;
#include "poi.h"
#include "pcap.h"
#include "gpx.h"
#include "evidence_csv.h"
#include "radio_policy.h"
// NM-CYD-C5 bring-up: draw UMBRAVOX on the real panel.
//
// This is the whole device side. Everything visual lives in ui/, compiled
// unchanged from what the simulator builds -- the only job here is to own the
// panel, own the backlight, and blit.
#include <Arduino.h>
#include <stdarg.h>
#include <Arduino_GFX_Library.h>

#include "screens.h"
#include "draw.h"
#include "framediff.h"
#include "gnss.h"
#include "gpstrack.h"
#include "gpshint.h"
#include <math.h>
#include "capture.h"
#include "blescan.h"
#include "touch.h"
#include "prefs.h"
#include "logging.h"
#include "discoverypolicy.h"
#include "sdlog.h"
#include "elog.h"
#include "themeload.h"
#include "sdcmd.h"
#include "enrollwin.h"
#include "dedup.h"
#include "meshlive.h"
#include "perflog.h"
#if defined(UMBRAVOX_SCAN_ENGINE)
#include "../ui/project.h"
#include "engine_adapter.h"   // Shared native UI engine, all screens
#include "panel_dma.h"         // [dma] line: the panel push state
#include "v2dev.h"            // UMBRAVOX 2.0 runner (UMBRAVOX_V2 builds only; empty otherwise)
#include "../ui/scan_frame.h"   // FRAMELOG line format (plan 5c)
#include "../ui/router.h"       // uinav::Screen (FRAMELOG tells Scan frames from the rest)
#endif
#include "alertlog.h"
#include "sound.h"
#include "meshcore.h"
#include "mesh.h"
#include "chanplan.h"
#include "balance.h"
#include "idlemode.h"
#include "autolog.h"
#include "filescan.h"
#include <new>
#include "files.h"
#include "rehome.h"
#include "phase.h"
#include <esp_now.h>
#if defined(UMBRAVOX_COEX_PREFER)
#include <esp_coexist.h>
#endif
#include "signatures.h"
#include "../ui/alert_repeat.h"
#include "nav.h"
#include "layout.h"
#include "palette.h"
#include "wigle.h"
#include "board.h"
#include <SPI.h>
#if (defined(WS_C5_35) || defined(WS_C5_28))
#include "ws_c5_expander.h"
#include "ws_c5_pmu.h"
#include "ws_c5_gps.h"
#include "font5x7.h"
#include <esp_system.h>
#include "esp_private/periph_ctrl.h"
#include "hal/spi_ll.h"
#include "soc/pcr_struct.h"
#endif

// ---- pins ------------------------------------------------------------------
// Per board, in board.h. Aliased here so the rest of this file reads as it
// always has.
static constexpr int8_t PIN_SCK  = board::PIN_SCK;
static constexpr int8_t PIN_MOSI = board::PIN_MOSI;
static constexpr int8_t PIN_MISO = board::PIN_MISO;
static constexpr int8_t PIN_CS   = board::PIN_CS;
static constexpr int8_t PIN_DC   = board::PIN_DC;
static constexpr int8_t PIN_RST  = board::PIN_RST;
static constexpr int    PANEL_W  = board::PANEL_W;
static constexpr int    PANEL_H  = board::PANEL_H;

#if !(defined(WS_C5_35) || defined(WS_C5_28))
static constexpr int8_t PIN_GPS_RX = board::PIN_GPS_RX;
static constexpr int8_t PIN_GPS_TX = board::PIN_GPS_TX;
static constexpr int    GPS_BAUD   = board::GPS_BAUD;
#endif

// 40MHz is the ceiling on this board, not a choice: measured 35ms/frame at
// both 40 and 80MHz, and 112ms at 10MHz, so the parameter works and 80 is
// being clamped. SPI above 40MHz needs the dedicated IOMUX pins, and SCK 6 /
// MOSI 7 here route through the GPIO matrix. The transfer cannot be made
// faster -- only smaller, which is what the dirty rectangles are for.
static constexpr int32_t SPI_HZ  = 40000000;

#if defined(WS_C5_35) || defined(WS_C5_28) || defined(UMBRAVOX_SCAN_ENGINE)
// Through Arduino's SPI class rather than Arduino_GFX's register-level ESP32
// bus, so the panel and the SD card share one owner of the bus (the global SPI
// instance). A soft reset leaves the bus's SPI block holding the previous
// firmware's state; setup() resets it before anything uses it.
static Arduino_DataBus* bus = new Arduino_HWSPI(PIN_DC, PIN_CS, PIN_SCK, PIN_MOSI, PIN_MISO, &SPI);
#else
static Arduino_DataBus* bus = new Arduino_ESP32SPI(PIN_DC, PIN_CS, PIN_SCK, PIN_MOSI, PIN_MISO);
#endif
// Native panels are portrait; board::ROTATION lands each landscape.
#if defined(WS_C5_35)
// ST7796, 320x480. "IPS" in Arduino_GFX means INVON, which this panel wants
// (Waveshare's own init sends 0x21).
static Arduino_TFT* gfx = new Arduino_ST7796(bus, PIN_RST, board::ROTATION, true /*IPS*/,
                                             320, 480);
#elif defined(WS_C5_28)
#include "ws_c5_28_display.h"
static Arduino_TFT* gfx = new Arduino_ST7789(bus, PIN_RST, board::ROTATION, true, 240, 320,
    0,0,0,0,ws28Init,sizeof ws28Init);
#else
static Arduino_TFT* gfx = new Arduino_ST7789(bus, PIN_RST, board::ROTATION, false /*IPS*/,
                                             240, 320);
#endif

#if defined(UMBRAVOX_SCAN_ENGINE)
// Only idle animation/orientation still need the legacy canvas in this build.
// Allocate after Arduino has initialized PSRAM; never fall back to scarce SRAM.
static ui::Canvas* canvasStorage = nullptr;
#define canvas (*canvasStorage)
#else
static ui::Canvas canvas;          // NM/default renderer keeps its hot SRAM canvas
#endif
// One doubled canvas row: 320 px landscape, 240 px portrait.
static_assert(2 * ui::W <= PANEL_W && 2 * ui::H <= PANEL_W, "lineBuf holds a doubled row either way");
static uint16_t   lineBuf[PANEL_W];
// Where the 2x canvas lands on the panel in the rotation now on the glass
// (board.h CANVAS_X/Y, or CANVAS_X/Y_TALL in portrait). applyOrientation().
static int canvasX = board::CANVAS_X, canvasY = board::CANVAS_Y;
#if !(defined(WS_C5_35) || defined(WS_C5_28))
static HardwareSerial gpsPort(1);
#else
// The last time anything touched the panel. The GPS shares the touch bus and
// stays off it while a finger is down (and briefly after), so a drag is never
// broken by a GPS cycle. loop() keeps it current.
static uint32_t lastContactMs = 0;
constexpr uint32_t GPS_TOUCH_QUIET_MS = 400;
static void gnssSink(char c, uint32_t now) { ui::Gnss::feed(c, now); }
#endif

// One canvas rect -> the panel at 2x, nearest neighbour, at the board's
// canvas origin (0,0 on the NM-CYD-C5, whose panel the canvas fills). Doubling into a line
// buffer and pushing each row twice keeps the transfer sequential, which is
// what matters: on a single-core C5 every millisecond in here is a
// millisecond not spent capturing.
// The canvas's runtime geometry (canvas.w x canvas.h, stride canvas.w) is
// what is clipped to and strided by: 160x120 landscape, 120x160 portrait.
static void blitRect(const uint16_t* src, const ui::Rect& r) {
    const int cw = canvas.w, ch = canvas.h;
    const int x0 = r.x < 0 ? 0 : r.x;
    const int y0 = r.y < 0 ? 0 : r.y;
    const int x1 = (r.x + r.w) > cw ? cw : (r.x + r.w);
    const int y1 = (r.y + r.h) > ch ? ch : (r.y + r.h);
    if (x1 <= x0 || y1 <= y0) return;
    const int w = x1 - x0;

    gfx->startWrite();
    gfx->writeAddrWindow(canvasX + x0 * 2, canvasY + y0 * 2,
                         w * 2, (y1 - y0) * 2);
    for (int y = y0; y < y1; y++) {
        const uint16_t* s = src + (size_t)y * cw + x0;
        for (int x = 0; x < w; x++) {
            lineBuf[x * 2]     = s[x];
            lineBuf[x * 2 + 1] = s[x];
        }
        gfx->writePixels(lineBuf, w * 2);
        gfx->writePixels(lineBuf, w * 2);
    }
    gfx->endWrite();
}

// The backlight, 0..255. A GPIO LEDC channel on the NM-CYD-C5; the I/O
// expander's PWM register on the Waveshare, where no GPIO reaches it.
// Turn the panel and the touch mapping to an orientation, live: no reboot.
// The canvas is resized here too, so nothing blits a stale geometry; the
// caller forces a full repaint of the frame being drawn, and
// ui::orientationChanged() throws away every screen's dirty history.
static void applyOrientation(uint8_t orient) {
    const bool tall = orient == ui::ORIENT_PORTRAIT && board::HAS_PORTRAIT;
    const uint8_t rot = tall ? board::ROTATION_TALL : board::ROTATION;
    gfx->setRotation(rot);
    touch::setRotation(rot);
    canvasX = tall ? board::CANVAS_X_TALL : board::CANVAS_X;
    canvasY = tall ? board::CANVAS_Y_TALL : board::CANVAS_Y;
    ui::sizeCanvas(canvas, tall ? ui::ORIENT_PORTRAIT : ui::ORIENT_LANDSCAPE);
    ui::orientationChanged();
    Serial.printf("display: %s (rotation %u)\n", tall ? "portrait" : "landscape", (unsigned)rot);
    // The portrait dirty tracking needs a 38 KB frame shadow in PSRAM. Without
    // it every portrait frame is a full blit (correct, ~35 ms): say so, once.
    static bool shadowLogged = false;
    if (tall && !shadowLogged && !ui::frameDiffReady()) {
        shadowLogged = true;
        Serial.println("display: no PSRAM for the portrait frame shadow -- full blits");
        elog::event(elog::WARN, "ui", "portrait: no PSRAM for the 38 KB frame shadow, every frame a full blit");
    }
}

static void setBacklight(uint8_t pwm) {
#if (defined(WS_C5_35) || defined(WS_C5_28))
    exio::backlight(pwm);
#else
    ledcWrite(board::PIN_BL, pwm);
#endif
}

#if (defined(WS_C5_35) || defined(WS_C5_28))
// --- the Waveshare's status strip --------------------------------------------
//
// The 2x canvas leaves an 80px band across the top of this panel. The battery
// lives there rather than in the canvas header, which is already full at 160
// pixels wide and is shared with a board that has no battery at all.
//
// What it shows is decided by the PMU, not guessed: power state always, and a
// percentage only when a cell is actually connected. On USB with no cell it
// says so -- a battery number there would be invented.
static void stripText(const pmu::Batt& b, char* out, size_t n, uint16_t& fg) {
    fg = pal::TEXT;
    if (!b.ok)        { snprintf(out, n, "%s", ""); return; }
    if (!b.cell)      { snprintf(out, n, "%s", b.usb ? "USB  NO CELL" : ""); fg = pal::DIM; return; }
    if (b.pct > 100) { snprintf(out, n, "BAT N/A"); fg = pal::DIM; return; }
    if (b.charging)   { snprintf(out, n, "CHG %u%%", (unsigned)b.pct); fg = pal::GREEN; return; }
    if (b.usb)        { snprintf(out, n, "USB %u%%", (unsigned)b.pct); fg = pal::GREEN; return; }
    snprintf(out, n, "BAT %u%% %u.%02uV", (unsigned)b.pct,
             (unsigned)(b.mv / 1000), (unsigned)(b.mv % 1000 / 10));
    if (b.pct <= 10)      fg = pal::RED;
    else if (b.pct <= 20) fg = pal::AMBER;
}

// Right-aligned in the strip, in the UI's own 5x7 face at 3x. Built a row at
// a time in lineBuf, so the whole band goes out as one window -- this only
// runs when the text changes, but there is no reason for it to flicker.
static void drawStrip(const char* text, uint16_t fg) {
    constexpr int S   = 3;
    constexpr int TOP = (board::CANVAS_Y - Font::H * S) / 2;
    const int x0 = PANEL_W - 16 - Font::width(text, S);
    gfx->startWrite();
    gfx->writeAddrWindow(0, TOP, PANEL_W, Font::H * S);
    for (int r = 0; r < Font::H; r++) {
        for (int x = 0; x < PANEL_W; x++) lineBuf[x] = RGB565_BLACK;
        for (int i = 0; text[i]; i++) {
            const uint8_t bits = Font::row(text[i], r);
            for (int c = 0; c < Font::W; c++) {
                if (!(bits & (0x10 >> c))) continue;
                for (int k = 0; k < S; k++) {
                    const int px = x0 + i * Font::ADV * S + c * S + k;
                    if (px >= 0 && px < PANEL_W) lineBuf[px] = fg;
                }
            }
        }
        for (int k = 0; k < S; k++) gfx->writePixels(lineBuf, PANEL_W);
    }
    gfx->endWrite();
}

// Set when something else painted over the strip (the SCAN engine clears the
// whole panel on exit), so the next tick redraws even if the text is unchanged.
static bool stripForced = true;
static void stripForce() { stripForced = true; }

static void stripTick(uint32_t now) {
    static char     shown[24] = "\x01";   // never matches, so the first tick draws
    static uint16_t shownFg = 0;
    char txt[24];
    uint16_t fg;
    stripText(pmu::read(now), txt, sizeof txt, fg);
    if (!stripForced && strcmp(txt, shown) == 0 && fg == shownFg) return;
    stripForced = false;
    drawStrip(txt, fg);
    snprintf(shown, sizeof shown, "%s", txt);
    shownFg = fg;
}
#endif

// Defined with the console helpers below.
namespace { static uint32_t writeWigle(Print& out, uint32_t& skipped); }

// What the logger needs from the capture tables (logging.h). The clear runs
// inside logging::tick, in the main loop between cap::tick and the draw --
// the same task and point as RESET COUNTERS -- so nothing draws from a table
// mid-clear.
namespace logwire {
uint32_t wifiUniques() { return cap::uniques(); }
uint32_t bleUniques()  { return blescan::uniques(); }
void clearTables()     { cap::rollover(); blescan::rollover(); }
void onRollover(const logging::RollInfo& r) {
    const char* why = r.reset ? "reset" : "rollover";
    if (!r.newName[0])
        elog::event(elog::INFO, "log", "%s at %u APs (%u BLE), not logging", why,
                    (unsigned)r.wifiAps, (unsigned)r.bleAddrs);
    else if (r.forced)
        elog::event(elog::WARN, "log", "%s at %u APs (%u BLE), new file %s, forced: "
                    "%u rows not written", why, (unsigned)r.wifiAps, (unsigned)r.bleAddrs,
                    r.newName, (unsigned)r.lost);
    else
        elog::event(elog::INFO, "log", "%s at %u APs (%u BLE), new file %s", why,
                    (unsigned)r.wifiAps, (unsigned)r.bleAddrs, r.newName);
}
uint32_t clockMs() { return millis(); }
void onStopLoss(uint32_t lost, bool reset) {
    elog::event(elog::WARN, "log", "%u rows not written at stop%s", (unsigned)lost,
                reset ? " (reset pending)" : "");
}
logging::Hooks hooks() {
    logging::Hooks h;
    h.wifi = &cap::logSource();
    h.ble  = &blescan::logSource();
    h.wifiUniques = wifiUniques;
    h.bleUniques  = bleUniques;
    h.clearTables = clearTables;
    h.onRollover  = onRollover;
    h.clockMs     = clockMs;
    h.onStopLoss  = onStopLoss;
    return h;
}
// RESET COUNTERS: the full reset, which logging turns into a rollover to a
// new file while logging (never a rewrite of the current one).
void resetAll() { cap::reset(); blescan::reset(); }
} // namespace logwire

// --- collector tier -------------------------------------------------------
//
// The CYD's half of the three-tier mesh. When coordinators register, the CYD
// stops being the nodes' Core and becomes the aggregator: it hands each
// coordinator a disjoint band slice, balances nodes across them, and folds
// the ClusterBatch frames they deliver through the same cap::ingest the Core
// uses. With NO coordinator registered this whole path is inert -- every hook
// returns false and meshcore runs the node mesh exactly as it does today, so
// the CYD<->node path is byte-for-byte unchanged.
//
// COLLECT_CHAN is mesh::REPORT_CHAN: the channel the CYD camps to hear both
// coordinator batches and, when running the mesh alone, node reports.
namespace collector {
namespace {

constexpr uint8_t  COLLECT_CHAN = mesh::REPORT_CHAN;
constexpr uint32_t COORD_TIMEOUT_MS = 20000;   // silent this long => gone

struct Coord {
    uint8_t  mac[6];
    bool     live;
    uint32_t lastMs;
    uint8_t  clusterId;
    uint16_t nodes;        // nodes balanced onto this coordinator
    uint8_t  lossPct;      // its cluster's report loss, from its last batch
    int16_t  carried;      // nodes the coordinator itself reports in its batches; -1 = it never said (older firmware)
};
// At most two slices exist (chanplan::partition never makes a third), so at
// most two coordinators ever get one -- ruling: a slice-less coordinator is
// never assigned.
Coord    coords_[2];
int      nCoord_ = 0;

// A node is pinned to the coordinator it was first balanced onto, so repeated
// Hellos do not bounce it between clusters or double-count.
struct NodeMap { uint8_t mac[6]; uint8_t coord; bool used; };
NodeMap  nmap_[meshcore::MAX_NODES];

// The receive callback runs in the Wi-Fi task; tick() runs in loop(). Frames
// that must send a reply are queued here and drained in tick(), because
// esp_now_send() does not belong in the receive path.
enum EvKind : uint8_t { EV_REG, EV_HELLO };
struct Ev { uint8_t kind; uint8_t mac[6]; uint8_t wants5; };
Ev       evq_[16];
int      evN_ = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

uint8_t  bcast[6] = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF};
uint32_t batchesRx = 0, recsRx = 0;

bool macEq(const uint8_t* a, const uint8_t* b) {
    for (int i = 0; i < 6; i++) if (a[i] != b[i]) return false;
    return true;
}

void pushEv(uint8_t kind, const uint8_t* mac, uint8_t wants5) {
    portENTER_CRITICAL(&mux);
    if (evN_ < (int)(sizeof(evq_) / sizeof(evq_[0]))) {
        Ev& e = evq_[evN_++];
        e.kind = kind;
        for (int i = 0; i < 6; i++) e.mac[i] = mac[i];
        e.wants5 = wants5;
    }
    portEXIT_CRITICAL(&mux);
}

// Hand every live coordinator its slice (re-partitioning for the current
// count). partition returns the slice count; we honour it and never address a
// coordinator beyond it.
void reassignAll(int only = -1) {
    chanplan::Slice sl[2];
    const int n = chanplan::partition(nCoord_, sl);
    for (int i = 0; i < nCoord_ && i < n; i++) {
        if (only >= 0 && i != only) continue;
        mesh::CoordAssign a = {};
        a.h.magic = mesh::MAGIC;
        a.h.ver   = mesh::VERSION;
        a.h.netId = mesh::netId;
        a.h.kind  = mesh::MSG_CASSIGN;
        memcpy(a.h.mac, coords_[i].mac, 6);
        a.clusterId   = coords_[i].clusterId;
        a.reportChan  = sl[i].reportChan;
        a.collectChan = COLLECT_CHAN;
        a.nChan = sl[i].nChan > mesh::MAX_SLICE ? mesh::MAX_SLICE : sl[i].nChan;
        for (int k = 0; k < a.nChan; k++) a.chans[k] = sl[i].chans[k];
#if !UMBRAVOX_PASSIVE_ONLY
        esp_now_send(bcast, (const uint8_t*)&a, sizeof a);
        meshcore::queueTiming(coords_[i].mac);
#endif
    }
}

void handleReg(const uint8_t* mac, uint8_t wants5, uint32_t now) {
    (void)wants5;   // ignored for now: every board is dual-band, slices go out in registration order
    for (int i = 0; i < nCoord_; i++)
        if (coords_[i].live && macEq(coords_[i].mac, mac)) {
            coords_[i].lastMs = now;      // already ours; just re-assure it
            reassignAll(i);
            return;
        }
    // New coordinator. Only accept it if partition would actually give the
    // extra slice -- for a third coordinator it would not (partition caps at
    // two), so it is refused rather than left stranded with no channels.
    chanplan::Slice sl[2];
    const int want = chanplan::partition(nCoord_ + 1, sl);
    if (nCoord_ >= want) {
        static uint32_t lastWarn = 0;
        if (now - lastWarn > 5000) {
            lastWarn = now;
            Serial.printf("collector: coordinator %02X:%02X:%02X refused -- only %d "
                          "slices available\n", mac[3], mac[4], mac[5], want);
        }
        return;
    }
    const int idx = nCoord_++;
    for (int k = 0; k < 6; k++) coords_[idx].mac[k] = mac[k];
    coords_[idx].live = true;
    coords_[idx].lastMs = now;
    coords_[idx].clusterId = (uint8_t)idx;
    coords_[idx].nodes = 0;
    coords_[idx].carried = -1;
    coords_[idx].lossPct = 0;
    Serial.printf("collector: coordinator %02X:%02X:%02X -> cluster %d (%d live)\n",
                  mac[3], mac[4], mac[5], idx, nCoord_);
    reassignAll();
}

int findNode(const uint8_t* mac) {
    for (int i = 0; i < meshcore::MAX_NODES; i++)
        if (nmap_[i].used && macEq(nmap_[i].mac, mac)) return i;
    return -1;
}

// Pick the coordinator for a node: the live one with the fewest nodes, among
// those whose slice the node's radio can actually cover. A 2.4-only node
// never goes to the 5GHz slice (reportChan > 14 marks it).
int pickCoord(uint8_t wants5, const chanplan::Slice* sl, int nSlice) {
    // Marshal the live coordinator table into the flat arrays balance::pick
    // takes; the policy itself lives in balance.h so it can be tested at scale.
    bool     live[2]  = {false, false};
    uint16_t nodes[2] = {0, 0};
    uint8_t  rc[2]    = {0, 0};
    const int nc = nCoord_ < 2 ? nCoord_ : 2;
    for (int i = 0; i < nc; i++) { live[i] = coords_[i].live; nodes[i] = coords_[i].nodes; }
    const int ns = nSlice < 2 ? nSlice : 2;
    for (int i = 0; i < ns; i++) rc[i] = sl[i].reportChan;
    return balance::pick(wants5, live, nodes, rc, nCoord_, nSlice);
}

void handleHello(const uint8_t* mac, uint8_t wants5, uint32_t now) {
    if (nCoord_ == 0) return;
    chanplan::Slice sl[2];
    const int nSlice = chanplan::partition(nCoord_, sl);

    int c = findNode(mac);
    if (c >= 0) {
        c = nmap_[c].coord;
        if (c >= nCoord_ || !coords_[c].live) return;   // its coordinator went away
    } else {
        c = pickCoord(wants5, sl, nSlice);
        if (c < 0) return;
        int slot = -1;
        for (int i = 0; i < meshcore::MAX_NODES; i++) if (!nmap_[i].used) { slot = i; break; }
        if (slot >= 0) {
            for (int k = 0; k < 6; k++) nmap_[slot].mac[k] = mac[k];
            nmap_[slot].coord = (uint8_t)c;
            nmap_[slot].used = true;
        }
        coords_[c].nodes++;
    }
    (void)now;

    // Provisional report phase: this node's ordinal among the nodes pinned to
    // its coordinator, spread across the report window. The coordinator sends
    // its own Assign (the authoritative offset) once the node reports in;
    // until then this staggers a cluster's first deliveries instead of letting
    // them all land together. A full pin table falls back to "last in line".
    int ord = -1, total = 0;
    for (int i = 0; i < meshcore::MAX_NODES; i++) {
        if (!nmap_[i].used || nmap_[i].coord != c) continue;
        if (macEq(nmap_[i].mac, mac)) ord = total;
        total++;
    }
    if (ord < 0) { total = coords_[c].nodes; ord = total > 0 ? total - 1 : 0; }

    // Redirect the (unchanged) node: point it at the coordinator as its Core,
    // on the coordinator's report channel, sweeping that coordinator's slice.
    // The coordinator refines the per-node plan once the node reports in.
    mesh::Assign a = {};
    a.h.magic = mesh::MAGIC;
    a.h.ver   = mesh::VERSION;
    a.h.netId = mesh::netId;
    a.h.kind  = mesh::MSG_ASSIGN;
    memcpy(a.h.mac, mac, 6);
    memcpy(a.coreMac, coords_[c].mac, 6);
    a.reportChan = sl[c].reportChan;
    a.nChan = sl[c].nChan > mesh::MAX_ASSIGN ? mesh::MAX_ASSIGN : sl[c].nChan;
    for (int k = 0; k < a.nChan; k++) a.chans[k] = sl[c].chans[k];
    a.camp = 0;
    a.phaseMs = (uint16_t)mesh_phase::offset(ord, total, mesh::REPORT_MS);
#if !UMBRAVOX_PASSIVE_ONLY
    esp_now_send(bcast, (const uint8_t*)&a, sizeof a);
#endif
}

} // namespace

// True once at least one coordinator is live: the CYD then camps the
// collection channel and leaves node handling to the coordinators.
bool active() { return nCoord_ > 0; }

// Live coordinators, and the worst report loss among them. Both read the
// coordinator table the receive callback also writes, so take the same lock.
// Nodes the live coordinators carry: each coordinator's own count from its batches, or this handheld's tally for one that
// does not send it (older firmware).
int carriedNodes() {
    int n = 0;
    portENTER_CRITICAL(&mux);
    for (int i = 0; i < nCoord_; i++)
        if (coords_[i].live) n += coords_[i].carried >= 0 ? coords_[i].carried : coords_[i].nodes;   // its own count if it sends one
    portEXIT_CRITICAL(&mux);
    return n;
}

int count() {
    portENTER_CRITICAL(&mux);
    const int n = nCoord_;
    portEXIT_CRITICAL(&mux);
    return n;
}

uint8_t maxLossPct() {
    uint8_t m = 0;
    portENTER_CRITICAL(&mux);
    for (int i = 0; i < nCoord_; i++)
        if (coords_[i].live && coords_[i].lossPct > m) m = coords_[i].lossPct;
    portEXIT_CRITICAL(&mux);
    return m;
}

// The frame hook meshcore calls before its own node handling. Returns true to
// claim a frame. With no coordinator yet, only a CoordReg is claimed; node
// Hellos and Reports fall through to meshcore untouched (byte-for-byte today).
bool onFrame(const uint8_t* src, const uint8_t* data, int len) {
    (void)src;
    // The CYD enrols others; it never adopts an invite itself. Claim and drop.
    if (len >= (int)sizeof(mesh::Hdr) &&
        ((const mesh::Hdr*)data)->kind == mesh::MSG_ENROLL) return true;
    if (mesh::valid(data, len, mesh::MSG_CREG, (int)sizeof(mesh::CoordReg))) {
        const mesh::CoordReg* c = (const mesh::CoordReg*)data;
        pushEv(EV_REG, c->h.mac, c->wants5);
        return true;
    }
    if (mesh::valid(data, len, mesh::MSG_CBATCH, mesh::CBATCH_MIN_LEN)) {
        const mesh::ClusterBatch* b = (const mesh::ClusterBatch*)data;
        // Only a coordinator we have registered may deliver. A batch never
        // creates a coordinator entry (only a CoordReg does), so a stray or
        // spoofed batch cannot fill the two slots and lock the real one out; a
        // coordinator we timed out re-registers with its own CoordReg.
        bool known = false;
        portENTER_CRITICAL(&mux);
        for (int i = 0; i < nCoord_; i++)
            if (coords_[i].live && macEq(coords_[i].mac, b->h.mac)) {
                coords_[i].lastMs = millis();
                coords_[i].lossPct = b->lossPct;
                coords_[i].carried = (int16_t)mesh::batchNodes(b, len);
                known = true;
            }
        portEXIT_CRITICAL(&mux);
        if (!known) return true;          // claimed, but not folded
        batchesRx++;
        // Answer every batch with the sender's CoordAssign. A coordinator is
        // only on this channel while it delivers, so this is how a missed or
        // changed assignment reaches it.
        pushEv(EV_REG, b->h.mac, 1);
        char ssid[21];
        for (int k = 0; k < b->count && k < mesh::MAX_BATCH; k++) {
            const mesh::Rec& rc = b->recs[k];
            const int n = rc.ssidLen > 20 ? 20 : rc.ssidLen;
            for (int j = 0; j < n; j++) ssid[j] = rc.ssid[j];
            ssid[n] = 0;
            cap::ingest(rc.bssid, rc.rssi, rc.chan,
                        rc.band ? ui::BAND_5 : ui::BAND_24, ssid, rc.ageMs,
                        (uint8_t)(b->clusterId + 1), rc.auth);
            recsRx++;
        }
        return true;
    }
    // A node announcing itself. Claim it only once coordinators exist, so the
    // zero-coordinator path is left entirely to meshcore.
    if (nCoord_ > 0 &&
        mesh::valid(data, len, mesh::MSG_HELLO, (int)sizeof(mesh::Hello))) {
        const mesh::Hello* hh = (const mesh::Hello*)data;
        pushEv(EV_HELLO, hh->h.mac, hh->wants5);
        return true;
    }
    // A Report still arriving straight at the CYD means its sender never moved
    // onto a coordinator -- it bound to the CYD before any coordinator existed,
    // or across a CYD reboot. Nudge it across with the same redirect a Hello
    // gets (rate-limited so a chatty node cannot storm us), then let the Report
    // fall through to meshcore so the node's catch is not lost during the cycle
    // it takes to migrate. wants5 is unknown from a Report, so assume dual-band;
    // a genuinely 2.4-only node mis-sent to a 5GHz cluster fails once and
    // re-Hellos with the right flag, self-correcting.
    static uint32_t lastStragglerMs = 0;
    if (mesh::valid(data, len, mesh::MSG_REPORT, (int)sizeof(mesh::Report)) &&
        straggler::shouldRedirect(nCoord_ > 0, millis(), lastStragglerMs, 400)) {
        lastStragglerMs = millis();
        pushEv(EV_HELLO, ((const mesh::Report*)data)->h.mac, 1);
    }
    return false;
}

void tick(uint32_t now) {
    // Drain the receive-path events into replies.
    for (;;) {
        Ev e;
        portENTER_CRITICAL(&mux);
        if (evN_ == 0) { portEXIT_CRITICAL(&mux); break; }
        e = evq_[--evN_];
        portEXIT_CRITICAL(&mux);
        if (e.kind == EV_REG)   handleReg(e.mac, e.wants5, now);
        if (e.kind == EV_HELLO) handleHello(e.mac, e.wants5, now);
    }

    // Expire a coordinator that has gone quiet, compacting the array so the
    // surviving one keeps cluster 0 (the whole-band slice) when it is alone.
    bool changed = false;
    uint8_t goneId[2];
    int nGone = 0;
    portENTER_CRITICAL(&mux);
    for (int i = 0; i < nCoord_; i++) {
        if (coords_[i].live && (now - coords_[i].lastMs) > COORD_TIMEOUT_MS) {
            if (nGone < 2) goneId[nGone++] = coords_[i].clusterId;
            // Free the dead coordinator's pins and shift the survivors' down
            // with the array, so each survivor keeps its real node count and a
            // migrating node is balanced against true loads.
            for (int k = 0; k < meshcore::MAX_NODES; k++) {
                if (!nmap_[k].used) continue;
                if (nmap_[k].coord == i) nmap_[k].used = false;
                else if (nmap_[k].coord > i) nmap_[k].coord--;
            }
            for (int j = i; j < nCoord_ - 1; j++) coords_[j] = coords_[j + 1];
            nCoord_--;
            i--;
            changed = true;
        }
    }
    portEXIT_CRITICAL(&mux);
    for (int g = 0; g < nGone; g++)
        Serial.printf("collector: coordinator cluster %u timed out\n", goneId[g]);
    if (changed) {
        for (int i = 0; i < nCoord_; i++) coords_[i].clusterId = (uint8_t)i;
        if (nCoord_ > 0) reassignAll();
    }
}

uint32_t batches() { return batchesRx; }   // MESHSTAT: batches / records taken from live coordinators
uint32_t records() { return recsRx; }
} // namespace collector

// The Arduino default (8 KB) is not enough on the CYD: the SD console's END path (loop -> pollConsole -> Console::finish ->
// note -> elog -> sdlog::append -> FatFs) peaks near 8.3 KB since the capture-file protection was added, and overflowed the
// stack ("Stack protection fault" on the first sdput END). 12 KB leaves about 4 KB of headroom for about 4 KB of internal RAM.
// Not on the Waveshare: its internal RAM already sits at the 55 KB floor (the [mem] line below), so it keeps the 8 KB default.
#if !(defined(WS_C5_35) || defined(WS_C5_28))
SET_LOOP_TASK_STACK_SIZE(12*1024);
#endif
void setup() {
    Serial.begin(115200);
    delay(200);
    Serial.println();
    Serial.println("UMBRAVOX bring-up");
#if defined(UMBRAVOX_SCAN_ENGINE)
    void* legacyPixels = heap_caps_malloc(sizeof(ui::Canvas), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!legacyPixels) {
        Serial.println("ui: FATAL -- no PSRAM for legacy animation canvas");
        for (;;) delay(1000);
    }
    canvasStorage = new (legacyPixels) ui::Canvas{};
    Serial.println("ui: legacy animation canvas in PSRAM");
#endif
    Serial.printf("chip  : %s rev %d, %d core(s)\n",
                  ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores());
    Serial.printf("flash : %u bytes\n", (unsigned)ESP.getFlashChipSize());
    Serial.printf("heap  : %u free\n", (unsigned)ESP.getFreeHeap());
    Serial.printf("canvas: %u bytes\n", (unsigned)sizeof(canvas));
    Serial.printf("psram : %u bytes (%u free)\n",
                  (unsigned)ESP.getPsramSize(), (unsigned)ESP.getFreePsram());

#if (defined(WS_C5_35) || defined(WS_C5_28))
    // Reset the SPI2 block (the panel's and SD card's bus) before anything
    // uses it. Arduino's spiStartBus() resets it on the ESP32/S2/S3/P4 but has
    // no C5 branch, and the old periph_module_reset() is non-functional on
    // the C5, so after a soft reset the block keeps the last firmware's state.
    // The registers are logged first, so a soft-reset boot can be compared
    // with a power-up one.
    Serial.printf("spi2: reset reason %d, PCR conf 0x%08lx clkm 0x%08lx (before)\n",
                  (int)esp_reset_reason(), (unsigned long)PCR.spi2_conf.val,
                  (unsigned long)PCR.spi2_clkm_conf.val);
    PERIPH_RCC_ATOMIC() {
        spi_ll_enable_bus_clock(SPI2_HOST, true);
        spi_ll_reset_register(SPI2_HOST);
        spi_ll_enable_clock(SPI2_HOST, true);
    }
    Serial.printf("spi2: PCR conf 0x%08lx clkm 0x%08lx (after reset)\n",
                  (unsigned long)PCR.spi2_conf.val, (unsigned long)PCR.spi2_clkm_conf.val);
    // Panel power and its reset are on the expander: they have to be up
    // before the panel can be initialised at all.
    exio::begin();
#endif
#if defined(WS_C5_28) || defined(NM_CYD_C5)
    pinMode(board::PIN_SD_CS,OUTPUT);
    digitalWrite(board::PIN_SD_CS,HIGH); // deselect SD before the first display transaction
#endif
#if defined(NM_CYD_C5)
    pinMode(board::PIN_TOUCH_CS,OUTPUT);
    digitalWrite(board::PIN_TOUCH_CS,HIGH);
#endif
    if (!gfx->begin(SPI_HZ)) {
        Serial.println("gfx->begin() FAILED");
        for (;;) delay(1000);
    }
    gfx->fillScreen(pal::VOID);

#if defined(UMBRAVOX_SCAN_ENGINE)
    // The native engine composes the whole board-sized panel in bounded
    // strips for every screen. Targets without the engine flag keep the
    // legacy canvas renderer.
    engineadapter::begin(gfx, PANEL_W, PANEL_H);
#endif
#if defined(UMBRAVOX_SCAN_ENGINE)
    // The CSV export's per-slot change signatures (3 KB) go in PSRAM: boot heap is tight.
    evidencecsv::setAllocator([](size_t n) -> void* { return heap_caps_calloc(n, 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); });
#endif

    // Arduino core 3.x LEDC. The old ledcSetup()/ledcAttachPin() pair is gone,
    // and ledcWrite() now takes the pin rather than a channel -- this is the
    // API break that makes porting core-2 firmware to the C5 expensive.
#if !(defined(WS_C5_35) || defined(WS_C5_28))
    ledcAttach(board::PIN_BL, 5000, 8);
#endif
    setBacklight(204);          // 80%, matching Settings' default

    // The panel's SPI bus is shared with the SD card (and, on the NM-CYD-C5,
    // the touch controller). Bring it up here, once, for whoever joins it --
    // not inside touch::begin(), which on a capacitive board is not on SPI.
    // -1 for CS: each device on the bus drives its own.
    SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, -1);

#if !(defined(WS_C5_35) || defined(WS_C5_28))
    // 2 KB of RX buffer (~2 s of NMEA at 9600 baud) instead of the default
    // 256 B (~0.25 s): a loop stall no longer loses sentences. arduino-esp32
    // 3.x only honours this before begin().
    gpsPort.setRxBufferSize(2048);
    gpsPort.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
#endif
    cap::begin();
    blescan::begin();
#if defined(UMBRAVOX_COEX_PREFER)
    // Field A/B (BLE under-reporting while WiFi scans): which radio gets the airtime when both want it.
    // 0 = WiFi, 1 = BLE, 2 = balanced; unset keeps the SDK default. Only the -coex* envs define it.
    {
        const esp_err_t ce = esp_coex_preference_set((esp_coex_prefer_t)UMBRAVOX_COEX_PREFER);
        elog::event(ce == ESP_OK ? elog::INFO : elog::WARN, "coex", "preference %d (0 wifi, 1 ble, 2 balanced): %s",
                    (int)UMBRAVOX_COEX_PREFER, esp_err_to_name(ce));
    }
#endif
    meshcore::begin();
    // The collector tier watches the same ESP-NOW receive path. Until a
    // coordinator registers it claims nothing, so the node mesh is unchanged.
    meshcore::setCollector(collector::onFrame);   // netId is loaded + logged in loop()
    touch::begin();
    // Before loop()'s first prefs::load(): a board without portrait clamps a
    // stored PORTRAIT to LANDSCAPE there.
    ui::setPortraitAllowed(board::HAS_PORTRAIT);
#if (defined(WS_C5_35) || defined(WS_C5_28))
    pmu::begin();     // on the touch bus, which exio::begin() opened
    gpsi2c::begin();  // so is the LC76G
#if !defined(UMBRAVOX_SCAN_ENGINE)
    // Native UI owns the whole panel, including its battery badge. Do not
    // paint the legacy USB/NO CELL strip before the first native frame.
    stripTick(millis());
#endif
#endif
    // Card first, then the session machine: it resumes into a fresh file when
    // the last run ended mid-session -- never the old one, which is left as
    // the power cut found it. A name already on the card is never reused
    // (logging counts past WD-NNNN files and skips any existing name).
    sdlog::begin();
    elog::begin();     // boot banner + reset reason to /diag.log (after the card)
    // Theme packs: after the card and the log (skips are logged), and before
    // loop()'s first prefs::load(), so a saved pack name finds its pack.
#if defined(UMBRAVOX_SCAN_ENGINE)
    if (!touch::startSampling()) Serial.println("touch: sampler creation FAILED");
#endif
    themeload::scan();
#if defined(UMBRAVOX_V2)
    v2dev::boot();                           // after the v1 packs: the built-in format-2 theme, or the one /themes/v2.txt names
#endif
        logging::begin(prefs::loggingWas(), logwire::hooks(), millis(), ui::Gnss::utcEpoch(millis()));
#if (defined(WS_C5_35) || defined(WS_C5_28))
    Serial.printf("panel up @ %d MHz SPI, GPS LC76G on I2C\n",
                  (int)(SPI_HZ / 1000000));
#else
    Serial.printf("panel up @ %d MHz SPI, GPS on GPIO %d @ %d\n",
                  (int)(SPI_HZ / 1000000), (int)PIN_GPS_RX, GPS_BAUD);
#endif
}

// Console logging that the compiler checks.
//
// Serial.printf() has no printf format attribute, so passing an int to a %s
// compiles clean and then dereferences it as a pointer. That crashed the
// board once already: an edit changed the arguments of the status line but
// its format string did not match, and `%s` got an integer 0.
__attribute__((format(printf, 1, 2)))
static void logf(const char* fmt, ...) {
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    Serial.print(buf);
}

// --- test alerts --------------------------------------------------------
// Send "TEST" over the console to walk the alert card through all three
// confidence levels. Kept rather than scaffolded out: there is no other way
// to see what a HIGH-confidence Flock alert looks like without standing in
// front of a Flock camera, and the card's colours are the thing most likely
// to need adjusting.
namespace {

struct TestStep { uint8_t threat, conf; const char* why; const char* name; };
const TestStep TEST_SEQ[] = {
    {ui::TH_FLOCK,   ui::CONF_HIGH, "FLOCK-MA-L",      "B4:1E:52"},
    {ui::TH_GLASSES, ui::CONF_MED,  "RAYBANMETA",      "4F:2A:08"},
    {ui::TH_CAMERA,  ui::CONF_LOW,  "TUYA",            "A4:C1:38"},
    // The two behavioural findings: measured, not matched.
    {ui::TH_DEAUTH,  ui::CONF_HIGH, "FLOOD",           "3C:A7:19 92/S"},
    {ui::TH_ROGUE,   ui::CONF_MED,  "SSID AUTH CLASH", "HOLLOWBROOK"},
    {ui::TH_FOLLOW,  ui::CONF_HIGH, "TRAVELLED WITH YOU", "A4:2C:1E 1.9KM"},
};
constexpr int  TEST_N  = (int)(sizeof(TEST_SEQ) / sizeof(TEST_SEQ[0]));
constexpr uint32_t TEST_STEP_MS = 5000;

int      testStep  = -1;          // -1 = not running
uint32_t testAt    = 0;

// Bridges the pure header sink to a Print, then appends both exporters.
struct PrintSink : ui_wigle::Sink {
    Print& p;
    PrintSink(Print& pp) : p(pp) {}
    void put(const char* s) override { p.print(s); }
};

static uint32_t writeWigle(Print& out, uint32_t& skipped) {
    PrintSink sink(out);
    ui_wigle::header(sink);
    const uint32_t w = cap::exportRows(out, skipped);
    const uint32_t b = blescan::exportRows(out, skipped);
    return w + b;
}

// Feed a synthesized NMEA sentence to the parser (computes the checksum), so a
// canned fix can be injected over the console to test the geolocated-row path
// without sky. `body` is everything between '$' and '*'.
static void injectNmea(const char* body) {
    uint8_t ck = 0;
    for (const char* p = body; *p; p++) ck ^= (uint8_t)*p;
    char s[96];
    snprintf(s, sizeof s, "$%s*%02X", body, (unsigned)ck);
    ui::Gnss::sentence(s, millis());
}

// --- enrolment: pairing a node/coordinator onto this CYD's private network ---
// ENROLL (from the UI or the console) mints a random private network id if this
// CYD is still open (id 0), saves it, and broadcasts an invite for 60s. An OPEN
// node/coordinator in range adopts the id and locks to it; already-enrolled gear
// ignores the invite, so a neighbour cannot steal a node that is already yours.
namespace enroll {
const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
enrollwin::State win;                // when to transmit, and for how long (enrollwin.h)
uint8_t  oldNet = 0;                 // the net we are telling our nodes to leave

// Any board still answering on this net: nodes heard in the last 20 s, or
// live coordinators. A reset stays up for as long as this is true. 20 s is the
// old node-table timeout: the table now keeps a silent node 75 s (meshlive.h),
// which would hold every reset up to 55 s longer for nothing.
bool boardsHeard() {
    return meshcore::heardWithin(millis(), meshlive::BOARD_QUIET_MS) > 0 || collector::active();
}

// ADOPT: mint a private net if still open, then invite open devices onto it.
void open(uint32_t nowMs) {
    if (win.mode == enrollwin::UNENROL) {
        Serial.println("enroll: a reset is still running -- wait for it to finish");
        return;                              // never abandon an un-enrol half way
    }
    if (mesh::netId == 0) {
        uint8_t id = 0;
        while (id == 0) id = (uint8_t)(esp_random() & 0xFF);   // 1..255
        mesh::netId = id;
        prefs::setNetId(id);
    }
    enrollwin::adopt(win, nowMs);
    Serial.printf("enroll: network %u open for %us -- power up an OPEN node now\n",
                  (unsigned)mesh::netId, (unsigned)(enrollwin::ADOPT_MS / 1000));
    elog::event(elog::INFO, "mesh", "enroll open, network=%u", (unsigned)mesh::netId);
}

// UNENROL: tell our own boards (on our net) to go open, and stay on this net
// until they have all gone, then go open ourselves.
void reset(uint32_t nowMs) {
    if (mesh::netId == 0) { win.mode = enrollwin::IDLE; return; }   // already open
    if (win.mode == enrollwin::UNENROL) return;                     // a double tap
    oldNet = mesh::netId;
    enrollwin::unenrol(win, nowMs);
    Serial.printf("enroll: resetting network %u -- staying on it until every board has left\n",
                  (unsigned)oldNet);
    elog::event(elog::INFO, "mesh", "enroll reset begins, network %u", (unsigned)oldNet);
}

// Recovery: put this CYD back on a known net, e.g. to reach boards a reset
// missed (their old net is in the diag log). 0 means open.
void setNet(uint8_t id) {
    mesh::netId = id;
    prefs::setNetId(id);
    win.mode = enrollwin::IDLE;
    Serial.printf("enroll: network set to %u%s\n", (unsigned)id, id ? "" : " (open)");
    elog::event(elog::INFO, "mesh", "network set to %u", (unsigned)id);
}

bool active(uint32_t nowMs) { (void)nowMs; return win.mode != enrollwin::IDLE; }
int  secsLeft(uint32_t nowMs) { return enrollwin::secsLeft(win, nowMs); }

void tick(uint32_t nowMs) {
    const bool unenrolling = win.mode == enrollwin::UNENROL;
    const enrollwin::Tick k = enrollwin::tick(win, nowMs, boardsHeard());
    if (k.done) {
        if (unenrolling) {                           // the CYD goes open last
            mesh::netId = 0; prefs::setNetId(0);
            Serial.println("enroll: back on the open network (id 0)");
            if (k.gaveUp) {
                // Boards were still answering at the cap: say so, and keep the
                // old net on record so NETSET can go back for them.
                Serial.printf("enroll: WARNING boards still answered on net %u -- "
                              "NETSET %u to go back for them\n", (unsigned)oldNet, (unsigned)oldNet);
                elog::event(elog::WARN, "mesh",
                            "reset gave up with boards still on network %u (NETSET %u to retry)",
                            (unsigned)oldNet, (unsigned)oldNet);
            } else {
                elog::event(elog::INFO, "mesh", "network %u cleared, back on the open network",
                            (unsigned)oldNet);
            }
        }
        return;
    }
    if (!k.send) return;
    mesh::Enroll e = {};
    e.h.magic = mesh::MAGIC;  e.h.ver  = mesh::VERSION;  e.h.kind = mesh::MSG_ENROLL;
    e.token   = mesh::ENROLL_TOKEN;
    const bool adopting = win.mode == enrollwin::ADOPT;
    e.h.netId = adopting ? mesh::netId : oldNet;
    e.reset   = adopting ? 0 : 1;
#if !UMBRAVOX_PASSIVE_ONLY
    esp_now_send(bcast, (const uint8_t*)&e, sizeof e);
#endif
}
} // namespace enroll

// --- installing packs over the wired console (device/sdcmd.h) -------------
// SDPUT/D/END/ABORT, SDDEL, SDRMDIR and REBOOT. The policy and the upload
// state machine are sdcmd's (host-tested); this is the card behind them.
// Every write happens here, in the loop task, a <= 96-byte chunk per console
// line, so the logger's own appends (also loop-task) never interleave with one.
namespace sdio {
struct CardIo : sdcmd::Io {
    bool present() override                         { return sdlog::present(); }
    bool exists(const char* p) override             { return sdlog::exists(p); }
    bool isDir(const char* p) override              { return sdlog::isDir(p); }
    bool mkdir(const char* p) override              { return sdlog::makeDir(p); }
    bool remove(const char* p) override             { return sdlog::removeFile(p); }
    bool rmdir(const char* p) override              { return sdlog::removeDir(p); }
    bool rename(const char* a, const char* b) override { return sdlog::renameFile(a, b); }
    bool tmpOpen(const char* p) override            { return sdlog::upOpen(p); }
    bool tmpAppend(const uint8_t* d, size_t n) override { return sdlog::upWrite(d, (uint32_t)n); }
    long tmpRead(uint32_t off, uint8_t* b, size_t n) override { return sdlog::upRead(off, b, (uint32_t)n); }
    bool tmpClose() override                        { return sdlog::upClose(); }
    bool crcOf(const char* p, uint32_t& size, uint32_t& crc) override {
        crc = 0;
        return sdlog::readEach(p, [](const uint8_t* d, uint32_t n, void* c) {
            *(uint32_t*)c = sdcmd::crc32(*(uint32_t*)c, d, n);
        }, &crc, size);
    }
    void note(bool warn, const char* msg) override {
        elog::event(warn ? elog::WARN : elog::INFO, "sd", "%s", msg);
    }
};
CardIo io;
sdcmd::Console console(io);
} // namespace sdio

// REBOOT: packs load only at boot. Write the logging session's held rows
// first (logging::stop drains them), keep the "was logging" flag so the
// next boot resumes into a fresh file as it would after a power cut, and
// save any settings still on the debounce timer.
static void rebootNow(const ui::Settings& set) {
    const bool was = logging::wantsActive();
    logging::stop(millis());
    gpx::tick("",ui::Gnss::fix(),millis(),0);

#if defined(UMBRAVOX_SCAN_ENGINE)
    evidencecsv::stop();
#endif
    prefs::setLogging(was);
    prefs::flush(set);
    elog::event(elog::INFO, "sys", "reboot requested on the console%s",
                was ? ", logging resumes at boot" : "");
    Serial.println("OK rebooting");
    Serial.flush();
    delay(100);
    esp_restart();
}

// Snapshot every writer at the point of deletion, including delayed stop flushes.
static capturepaths::ActiveFiles activeCaptureFiles(){
 capturepaths::ActiveFiles a;a.set(0,logging::fileName());a.set(1,gpx::activeFile());
#if defined(UMBRAVOX_SCAN_ENGINE)
 a.set(2,evidencecsv::activeFile(0));a.set(3,evidencecsv::activeFile(1));
 a.set(4,(pcap::active()||pcap::pending())?pcap::fileName():"");
#endif
 return a;
}

// THEME <n>: a development aid (like TEST and PERF): ask for theme n as if it had been picked in Settings. The draw path
// applies it (it owns the settings); not saved. Lets a pack's load-on-select be exercised from the host.
static volatile int consoleTheme = -1;

// Returns true when REBOOT was received (loop() restarts the board).
bool pollConsole() {
    static sdcmd::LineBuf lb;
    char reply[sdcmd::REPLY_CAP];
    if (sdio::console.tick(millis(), reply, sizeof reply)) Serial.println(reply);
    const uint32_t sliceStart = millis();
    uint32_t lastByte = sliceStart;
    for (;;) {                                    // one pass; during an upload it repeats while chunks keep coming (sdcmd::pollAgain)
    while (Serial.available()) {
        lastByte = millis();
        const sdcmd::LineBuf::Kind k = lb.feed((char)Serial.read());
        if (k == sdcmd::LineBuf::NONE) continue;
        if (k == sdcmd::LineBuf::OVERLONG) {
            Serial.printf("ERR line too long (max %u)\n", (unsigned)sdcmd::LINE_CAP);
            continue;
        }
        if (k == sdcmd::LineBuf::BADBYTE) {
            // Line noise (a garbage byte as the port opens): never a command.
            if (sdio::console.uploading()) Serial.println("ERR non-printable byte in line");
            else Serial.println("unknown command (non-printable bytes, ignored)");
            continue;
        }
        const char* line = lb.buf;
        {
            const auto protectedFiles=activeCaptureFiles();
            const sdcmd::Action a = sdio::console.line(line, millis(), logging::fileName(),
                                                       reply, sizeof reply, &protectedFiles);
            if (a == sdcmd::REBOOT) return true;      // rebootNow prints the reply
            if (a == sdcmd::HANDLED) { Serial.println(reply); continue; }
        }
        {
#if defined(UMBRAVOX_SCAN_ENGINE)
            if(!strcmp(line,"PCAP ON")){
                if(pcap::start()){
                    if(!cap::setRawCapture(true)){pcap::stop();Serial.println("ERR PCAP radio filter");}
                }
                Serial.printf("pcap: %s %s (uptime timestamps)\n",pcap::status(),pcap::fileName());
            }else if(!strcmp(line,"PCAP OFF")) {pcap::stop();cap::setRawCapture(false);Serial.println("pcap: draining queued frames");}
            else if(!strcmp(line,"PCAP")){Serial.printf("pcap: %s file=%s written=%lu dropped=%lu batches=%lu queue_peak=%lu\n",pcap::status(),pcap::fileName(),(unsigned long)pcap::written(),(unsigned long)pcap::dropped(),(unsigned long)pcap::batches(),(unsigned long)pcap::peakQueue());}
            else if(!strcmp(line,"EVIDENCE CSV")){Serial.printf("evidence csv: %s committed rows=%lu\n",evidencecsv::status(),(unsigned long)evidencecsv::rows());}
            else
#endif
            if (!strcmp(line,"GPX")) {
                Serial.printf("gpx: %s file=%s points=%lu\n",gpx::status(),gpx::fileName(),(unsigned long)gpx::points());
            } else if (!strcmp(line,"DWELL")) {
                Serial.printf("dwell: %u ms\n",consoleDwell);
            } else if (!strncmp(line,"DWELL ",6)) {
                char* end=nullptr;
                const long value=strtol(line+6,&end,10);
                if(end!=line+6 && *end==0 && value>=100 && value<=600){
                    dwellRequested=(int)value;
                    Serial.printf("dwell: requested %ld ms\n",value);
                }else Serial.println("ERR DWELL expects 100..600 milliseconds");
            } else if (!strcmp(line,"DISCOVERY ACTIVE")) {
                discoveryRequested=1;Serial.println("discovery: ACTIVE requested (Wi-Fi + BLE)");
            } else if (!strcmp(line,"DISCOVERY PASSIVE")) {
                discoveryRequested=0;Serial.println("discovery: PASSIVE requested");
            } else if (!strcmp(line,"DISCOVERY")) {
                const auto& m=discovery::metrics();
                Serial.printf("discovery: busy=%u started=%lu completed=%lu failed=%lu omitted=%lu\n",(unsigned)discovery::busy(),(unsigned long)m.started,(unsigned long)m.completed,(unsigned long)m.failed,(unsigned long)m.omitted);
            } else if (!strcmp(line,"BRIDGE")) {
                Serial.printf("bridge: %s\n",blebridge::status());
            } else if (!strncmp(line, "THEME", 5)) {
                const int n = atoi(line + 5);
                if (n >= 0 && n < pal::themeCount()) { consoleTheme = n; Serial.printf("theme %d requested (%s)\n", n, pal::themeName((uint8_t)n)); }
                else Serial.printf("THEME 0..%d\n", pal::themeCount() - 1);
            } else if (!strncmp(line, "FRAMELOG", 8)) {
#ifdef UMBRAVOX_SCAN_ENGINE
                const bool on = atoi(line + 8) != 0;
                engineadapter::frameLog(on);
                Serial.printf("framelog: %s\n", engineadapter::frameLogOn() ? "on (one [frm] line per scan frame; the screen stays lit)" : on ? "off (no PSRAM)" : "off");
#else
                Serial.println("framelog: engine builds only");
#endif
#if defined(UMBRAVOX_V2)
            } else if (!strncmp(line, "OMENSDEMO", 9)) {          // bench only: fake Omens rows to page (no RF, never logged)
                const int want = line[9] ? atoi(line + 9) : 9;
                Serial.printf("omensdemo: %d fake rows\n", alertlog::pushDemo(millis(), want));
            } else if (!strncmp(line, "V2REDRAW", 8)) {            // bench only: repaint the v2 screen flat out (with FRAMELOG 1 it streams [fv2]); never saved
                // V2REDRAW 0 | V2REDRAW 1 (whole screen) | V2REDRAW 1 <y0> <y1> (rows y0..y1 inclusive, full width)
                // | V2REDRAW 1 <y0> <y1> <x0> <x1> (that rect, columns x0..x1 inclusive: one column region)
                // | V2REDRAW 1 <y0> <y1> <x0> <x1> <n> (the same rect as n equal column regions, 1..12)
                int on = 0, y0 = 0, y1 = 0, x0 = 0, x1 = 0, np = 1;
                const int got = sscanf(line + 8, "%d %d %d %d %d %d", &on, &y0, &y1, &x0, &x1, &np);
                if (on && (got == 2 || got == 4)) {                   // "V2REDRAW 1 120": a typo'd band, not a full repaint
                    Serial.println("v2redraw: bad band (V2REDRAW 1 y0 y1 [x0 x1]: both rows, both columns, or none)");
                } else if (got >= 3 && on && !(y0 >= 0 && y0 <= y1 && y1 <= PANEL_H - 1)) {
                    Serial.printf("v2redraw: bad band (V2REDRAW 1 y0 y1, 0 <= y0 <= y1 <= %d)\n", PANEL_H - 1);
                } else if (got >= 5 && on && !(x0 >= 0 && x0 <= x1 && x1 <= PANEL_W - 1)) {
                    Serial.printf("v2redraw: bad rect (V2REDRAW 1 y0 y1 x0 x1, 0 <= x0 <= x1 <= %d)\n", PANEL_W - 1);
                } else if (got >= 6 && on && !(np >= 1 && np <= 12 && x1 - x0 + 1 >= np)) {
                    Serial.println("v2redraw: bad parts (V2REDRAW 1 y0 y1 x0 x1 n, 1 <= n <= 12 and n <= x1 - x0 + 1)");
                } else {
                    engineadapter::v2Redraw(on != 0, y0, got >= 3 ? y1 + 1 : 0, x0, got >= 5 ? x1 + 1 : 0, got >= 6 ? np : 1);
                    if (engineadapter::v2RedrawOn() && got >= 5) Serial.printf("v2redraw: on %d %d %d %d %d\n", y0, y1, x0, x1, got >= 6 ? np : 1);
                    else if (engineadapter::v2RedrawOn() && got >= 3) Serial.printf("v2redraw: on %d %d\n", y0, y1);
                    else Serial.printf("v2redraw: %s\n", engineadapter::v2RedrawOn() ? "on" : on ? "off (no PSRAM)" : "off");
                }
            } else if (!strncmp(line, "V2SWEEP", 7)) {            // bench only: V2SWEEP 0 freezes the Scan sweep (the radar pass-cost rect pair), 1 restores it; RAM only, never saved
                int on = -1;
                if (sscanf(line + 7, "%d", &on) == 1 && (on == 0 || on == 1)) {
                    engineadapter::v2Sweep(on != 0);
                    if (on) Serial.println("v2sweep: on"); else Serial.println("v2sweep: off");
                } else {
                    Serial.println("v2sweep: usage V2SWEEP 0|1");
                }
            } else if (!strncmp(line, "MESHDEMO", 8)) {           // bench only: fake mesh nodes to page (no RF, never logged)
                const int want = line[8] ? atoi(line + 8) : 3;
                const int n = want < 0 ? 0 : want > ui::MAX_NODE_ROWS ? ui::MAX_NODE_ROWS : want;
                v2dev::meshDemo(n);
                Serial.printf("meshdemo: %d fake nodes\n", n);
#endif
            } else if (!strncmp(line, "TEST", 4)) {
                testStep = 0;
                testAt   = millis();
                Serial.printf("test alert: %d steps, %d ms each\n", TEST_N, (int)TEST_STEP_MS);
            } else if (!strncmp(line, "MESHSTAT", 8)) {
                uint32_t tot, mg, vr, ln, ns;
                meshcore::rxStats(tot, mg, vr, ln, ns);
                logf("meshstat: callbacks=%lu  rejected: magic=%lu ver=%lu "
                     "len=%lu noslot=%lu  accepted reports=%lu\n",
                     (unsigned long)tot, (unsigned long)mg, (unsigned long)vr,
                     (unsigned long)ln, (unsigned long)ns,
                     (unsigned long)meshcore::reportsRx());
                logf("meshstat: coordinator batches=%lu records=%lu nodes carried=%d\n",
                     (unsigned long)collector::batches(), (unsigned long)collector::records(), collector::carriedNodes());
            } else if (!strncmp(line, "WIGLE", 5)) {
                // One file, two sources. Main owns the markers; the header
                // lives in wigle.h so Serial and the SD file cannot disagree.
                Serial.println("=== WIGLE BEGIN ===");
                uint32_t skipped = 0;
                const uint32_t n = writeWigle(Serial, skipped);
                logf("=== WIGLE END === %lu rows, %lu skipped "
                     "(no position or no UTC)\n",
                     (unsigned long)n, (unsigned long)skipped);
            } else if (!strncmp(line, "SDLS", 4)) {
                const char* d = line + 4;
                while (*d == ' ') d++;
                if (!*d) d = "/";
                Serial.printf("=== SDLS %s ===\n", d);
                sdlog::list(Serial, d);
                Serial.println("=== SDLS END ===");
            } else if (!strncmp(line, "SDCAT", 5)) {
                const char* nm = line + 5;
                while (*nm == ' ') nm++;
                char path[sdcmd::LINE_CAP + 8];
                if (*nm != '/') { snprintf(path, sizeof path, "/%s", nm); nm = path; }
                Serial.printf("=== SDCAT %s ===\n", nm);
                if (!sdlog::dump(Serial, nm)) Serial.println("sdlog: no such file");
                Serial.println("=== SDCAT END ===");
            } else if (!strncmp(line, "GPSFIX", 6)) {
                // Canned fix for bench testing without sky. Run it a few times
                // over ~10s so re-heard APs get stamped located.
                injectNmea("GPRMC,120000.00,A,3746.4940,N,12225.1640,W,0.0,0.0,190126,,,A");
                injectNmea("GPGGA,120000.00,3746.4940,N,12225.1640,W,1,08,0.9,10.0,M,0.0,M,,");
                Serial.println("gpsfix: injected 37.7749,-122.4194 (2026-01-19)");
            } else if (!strcmp(line, "GPS")) {
                // Receiver status on any board; the I2C link counters only
                // where the GPS is on I2C.
#if (defined(WS_C5_35) || defined(WS_C5_28))
                const gpsi2c::Stats& g = gpsi2c::stats();
                Serial.printf("gps: i2c cycles %lu bytes %lu empty %lu fails %lu recov %lu wakes %lu\n",
                              (unsigned long)g.cycles, (unsigned long)g.bytes, (unsigned long)g.empty,
                              (unsigned long)g.fails, (unsigned long)g.recov, (unsigned long)g.wakes);
                Serial.printf("gps: transfer write-fails 50=%lu 54=%lu 58=%lu short-54=%lu budget-skips=%lu last-wire-status=%lu\n",
                              (unsigned long)g.writeFailures[0], (unsigned long)g.writeFailures[1],
                              (unsigned long)g.writeFailures[2], (unsigned long)g.shortReads,
                              (unsigned long)g.budgetExhausted, (unsigned long)g.lastWriteError);
#endif
                // The bring-up facts in three lines: is anything arriving,
                // does it parse, and what does the receiver say about the sky.
                const ui::Gnss::Counts& k = ui::Gnss::counts();
#if (defined(WS_C5_35) || defined(WS_C5_28))
                Serial.printf("gps: LC76G on I2C, bytes %lu, ", (unsigned long)k.bytes);
#else
                Serial.printf("gps: uart rx GPIO %d @ %d (module TXD -> P5 RX; TX unused), bytes %lu, ",
                              (int)PIN_GPS_RX, GPS_BAUD, (unsigned long)k.bytes);
#endif
                if (k.bytes) Serial.printf("last byte %lu ms ago\n", (unsigned long)(millis() - k.lastByteMs));
                else         Serial.println("no byte yet");
                Serial.printf("gps: nmea good %lu bad %lu | RMC %lu GGA %lu GSA %lu GSV %lu TXT %lu other %lu\n",
                              (unsigned long)ui::Gnss::good(), (unsigned long)ui::Gnss::bad(),
                              (unsigned long)k.rmc, (unsigned long)k.gga, (unsigned long)k.gsa,
                              (unsigned long)k.gsv, (unsigned long)k.txt, (unsigned long)k.other);
                const ui::Gnss::Status& st = ui::Gnss::status();
                const ui::Gnss::Fix& f = ui::Gnss::fix();
                static const char* const MODE[] = {"?", "none", "2D", "3D"};
                Serial.printf("gps: quality %u mode %s, sats %u in GGA, in view %u, hdop %u.%02u, date %s, fix %s",
                              (unsigned)st.quality, MODE[st.mode <= 3 ? st.mode : 0], (unsigned)st.sats,
                              (unsigned)ui::Gnss::inView(), (unsigned)(st.hdop100 / 100),
                              (unsigned)(st.hdop100 % 100), ui::Gnss::utcEpoch(millis()) ? "yes" : "no",
                              ui::Gnss::fresh(millis()) ? "FIXED" : "NO GPS");
                if (f.valid)
                    Serial.printf(", last at %.5f,%.5f used %u, %lu ms old", f.lat7 / 1e7, f.lon7 / 1e7,
                                  (unsigned)f.used, (unsigned long)(millis() - f.atMs));
                Serial.println();
            } else if (!strncmp(line, "PERF", 4)) {
                Serial.println("=== PERF BEGIN ===");
                perflog::dump(Serial);
                Serial.println("=== PERF END ===");
            } else if (!strncmp(line, "DIAG", 4)) {
                Serial.println("=== DIAG BEGIN ===");
                elog::dump(Serial);
                Serial.println("=== DIAG END ===");
            } else if (!strncmp(line, "ENROLL", 6)) {
                enroll::open(millis());
            } else if (!strncmp(line, "NETRESET", 8)) {
                enroll::reset(millis());
            } else if (!strncmp(line, "NETSET", 6)) {
                const char* a = line + 6;
                while (*a == ' ') a++;
                int v = atoi(a);
                if (v < 0 || v > 255 || !*a) Serial.println("usage: NETSET <0..255>  (0 = open)");
                else enroll::setNet((uint8_t)v);
            } else {
                Serial.printf("unknown command '%s' "
                              "(try TEST, WIGLE, SDLS [dir], SDCAT <file>, DIAG, PERF, GPS, GPSFIX, ENROLL, NETRESET, NETSET <id>, "
                              "SDPUT, SDDEL <path>, SDRMDIR <folder>, REBOOT)\n", line);
            }
        }
    }
    if (!sdcmd::pollAgain(sdio::console.uploading(), sliceStart, lastByte, millis())) break;
    delay(1);                                     // let the other tasks run; the host's next chunk is on its way
    }
    return false;
}

// Fills `s` from the test sequence if one is running. Deliberately ignores
// the ALERT floor -- the point is to see the card, including the LOW one the
// floor would normally hide.
// --- FILES: the session logs on the card (ui/files.h, device/filescan.h) ---
//
// The list is rebuilt only when the screen opens, after a delete, and when
// the logging session's file changes while it is up -- never per frame. One
// walk of recognized recording folders, on the loop task: at most
// filescan::MAX_ENTRIES (512) entries or filescan::BUDGET_MS (1 s) of wall
// clock. No free-space figure: FatFs's free count (f_getfree, behind
// SD.usedBytes/totalBytes) scanned the whole FAT for 8.4 s on the 28.9 GB
// test card, blocking the loop and the SD volume, so nothing in the firmware
// asks for it. FILES shows the card's capacity (its CSD, read at mount) and
// the total of the logs the walk already saw. The 1 s budget is checked
// between SD operations, not a hard I/O deadline. Capture keeps running
// in the Wi-Fi/BLE callbacks; the GPS UART
// buffers 2 s; logging's next flush is late. The walk is recorded by sdlog's
// stall meter. Nothing transmits.
namespace files {
// The list lives in PSRAM, allocated on first use: internal RAM is
// what Wi-Fi and BLE run short of. If it cannot be had, FILES reads NO CARD.
ui::FileList* L = nullptr;
bool ensure() {
    static bool tried = false;
    if (L || tried) return L != nullptr;
    tried = true;
    void* p = heap_caps_malloc(sizeof(ui::FileList), MALLOC_CAP_SPIRAM);
    if (!p) p = malloc(sizeof(ui::FileList));
    if (!p) { elog::event(elog::ERR, "files", "no memory for the log list"); return false; }
    L = new (p) ui::FileList();
    return true;
}
capturepaths::ActiveFiles activeSeen;
void refreshActive(ui::Nav& nav){
 if(!L)return;filescan::markActive(*L,activeCaptureFiles());
 const int sel=nav.fileSel;
 ui::filesSetActive(nav,sel>=0&&sel<L->n&&L->rows[sel].active?sel:-1);
}
uint32_t clockMs(){return millis();}

void scan(ui::Nav& nav) {
    if (!ensure()) {                         // nothing to list into: NO CARD
        nav.filesN = 0; nav.fileSel = -1; nav.fileConfirm = false;
        ui::filesSetActive(nav, -1);
        return;
    }
    ui::FileList& list = *L;
    char prev[ui::FILE_NAME_MAX] = "";
    if (nav.fileSel >= 0 && nav.fileSel < list.n) strcpy(prev, list.rows[nav.fileSel].name);
    const uint32_t t0 = millis();
    if(!sdlog::present())filescan::reset(list);
    else {
        static filescan::Browser browser;
        const filescan::BrowseIo io{sdlog::isDir,sdlog::listDirSized,clockMs};
        browser.scan(list,io);list.cardMB=sdlog::cardMB();
    }
    activeSeen=activeCaptureFiles();
    ui::filesRescanned(nav,list,prev);refreshActive(nav);
    Serial.printf("files: %u logs listed (%u on card%s) in %lu ms\n", (unsigned)list.n,
                  (unsigned)list.found, list.partial ? ", walk bounded" : "",
                  (unsigned long)(millis() - t0));
}

bool cardExists(const char* p) { return sdlog::exists(p); }
bool cardIsDir(const char* p)  { return sdlog::isDir(p); }
bool cardRemove(const char* p) { return sdlog::removeFile(p); }

// Delete the identity frozen from the selected row. The policy is
// re-checked on the NAME against the live session, and the card goes through
// SDDEL's sequence (exists, not a directory, remove): filescan::removeLog.
bool remove(const char* name) {
    if(!name||!*name)return false;
    char path[ui::FILE_NAME_MAX + 1];
    if (!filescan::pathOf(name, path, sizeof path)) return false;
    const uint32_t size = sdlog::sizeOf(path);
    const filescan::RemoveIo io{cardExists, cardIsDir, cardRemove};
    switch (filescan::removeLog(path, activeCaptureFiles(), io)) {
        case filescan::RM_OK:
            elog::event(elog::INFO, "files", "deleted %s (%lu bytes) from the screen", path,
                        (unsigned long)size);
            return true;
        case filescan::RM_REFUSED:
            elog::event(elog::WARN, "files", "refused to delete %s from the screen: %s", path,
                        filescan::deleteCheck(path, activeCaptureFiles()));
            return false;
        case filescan::RM_MISSING:
            elog::event(elog::WARN, "files", "delete %s from the screen: no such file", path);
            return false;
        case filescan::RM_DIR:
            elog::event(elog::WARN, "files", "delete %s from the screen: is a directory", path);
            return false;
        default:
            elog::event(elog::WARN, "files", "delete %s from the screen failed", path);
            return false;
    }
}
} // namespace files

bool testAlert(ui::State& s, uint32_t nowMs) {
    if (testStep < 0) return false;
    if (nowMs - testAt >= TEST_STEP_MS) {
        testAt = nowMs;
        if (++testStep >= TEST_N) { testStep = -1; return false; }
    }
    const TestStep& st = TEST_SEQ[testStep];
    s.alertActive = true;
    s.alertThreat = st.threat;
    s.alertConf   = st.conf;
    snprintf(s.alertWhy,  sizeof(s.alertWhy),  "%s", st.why);
    snprintf(s.alertName, sizeof(s.alertName), "%s", st.name);
    return true;
}

} // namespace

// P3 boot-stall finder (diagnostic, remove once the culprit is deferred): the
// ~2.5s one-time freeze at ~5s uptime is a single loop section doing blocking
// SD / init work. We cannot profile from the build host, so the device names it
// -- any wrapped section that blocks longer than the threshold logs once via
// elog ("stall: <what> blocked N ms"). Two micros() reads per wrapped call.
static inline void bootStall(const char* what, uint32_t startUs) {
    const uint32_t ms = (micros() - startUs) / 1000;
    if (ms > 250) elog::event(elog::WARN, "stall", "%s blocked %lu ms", what, (unsigned long)ms);
}

void loop() {
    static uint32_t frame = 0;
    static bool storageWriteError=false; // remain visible until reboot
    static ui::Dirty dirty;
    const uint32_t t0 = millis();
    perflog::loopStart(t0);        // the gap between loops is the stall we want to see
    static uint32_t prevLoopMs = 0;
    const uint32_t loopGap = prevLoopMs ? t0 - prevLoopMs : 0;
    prevLoopMs = t0;
    static uint32_t loopGapMax = 0;
    if(loopGap>loopGapMax)loopGapMax=loopGap;

    // Engine builds read the periodic sampler's cache; completed presses are
    // retained separately. Other boards continue synchronous polling here.
    const uint32_t touchStart=micros();
    const touch::Point tp = touch::read();
    bootStall("touch read",touchStart);
#if (defined(WS_C5_35) || defined(WS_C5_28))
    if (tp.any) lastContactMs = millis();
#endif

#if !(defined(WS_C5_35) || defined(WS_C5_28))
    // Drain the receiver every frame. At 9600 baud a frame's worth is well
    // under 100 bytes, so this never blocks long enough to matter.
    while (gpsPort.available()) ui::Gnss::feed((char)gpsPort.read(), millis());
    // Bring-up: one line each, once per boot, if the wiring or the baud is
    // wrong. A compare per loop; see gpshint.h. elog mirrors to Serial.
    {
        static gpshint::Watch gpsWatch;
        switch (gpsWatch.check(millis(), ui::Gnss::counts().bytes, ui::Gnss::good())) {
        case gpshint::NO_DATA:
            elog::event(elog::WARN, "gps", "no data on GPIO %d: check TXD->P5 RX, 3.3V power, GND",
                        (int)PIN_GPS_RX);
            break;
        case gpshint::NO_PARSE:
            elog::event(elog::WARN, "gps", "%lu bytes on GPIO %d but no valid NMEA: baud mismatch? (expecting %d)",
                        (unsigned long)ui::Gnss::counts().bytes, (int)PIN_GPS_RX, GPS_BAUD);
            break;
        default: break;
        }
    }
#else
    // One bounded synchronous LC76G cycle (engine: 128 B / 125 ms), never
    // while the panel is being touched. See ws_c5_gps.h.
    if (millis() - lastContactMs >= GPS_TOUCH_QUIET_MS) { const uint32_t _s = micros(); gpsi2c::tick(gnssSink, millis()); bootStall("gps tick", _s); }
#endif

    { const uint32_t _s = micros(); cap::tick(millis()); bootStall("cap tick", _s); }
    // While a coordinator is live the CYD is a pure collector: its Core stops
    // handing out assignments so it never re-claims a node the collector has
    // placed on a coordinator (which would otherwise fight the redirect).
    meshcore::setAssigning(!collector::active());
    { const uint32_t _s = micros(); meshcore::tick(millis()); bootStall("meshcore tick", _s); }
    { const uint32_t _s = micros(); collector::tick(millis()); bootStall("collector tick", _s); }
    { const uint32_t _s = micros(); enroll::tick(millis()); bootStall("enroll tick", _s); }
    { const uint32_t _s = micros(); blescan::tick(millis()); bootStall("blescan tick", _s); }
    { const uint32_t _s=micros(); blebridge::tick(millis()); bootStall("bridge tick",_s); }
    { const uint32_t _s = micros(); logging::tick(millis(), ui::Gnss::utcEpoch(millis())); bootStall("logging tick", _s); }
    {
        const uint32_t start=micros(),now=millis();
        const auto& fix=ui::Gnss::fix();
        const uint32_t epoch=ui::Gnss::utcEpoch(now),ageSeconds=(now-fix.atMs)/1000;
        // utcEpoch extrapolates forward: do not call it with a past fix.atMs.
        gpx::tick(logging::state()==logging::ACTIVE && logging::wantsActive() ? logging::fileName() : "",
                  fix,now,epoch>=ageSeconds ? epoch-ageSeconds : 0);
        bootStall("gpx tick",start);
        if(gpx::takeError()){storageWriteError=true;elog::event(elog::WARN,"gpx","track write failed: %s; stopped for this session",gpx::fileName());}
    }
#if defined(UMBRAVOX_SCAN_ENGINE)
    {const uint32_t start=micros();
    evidencecsv::tick(logging::state()==logging::ACTIVE && logging::wantsActive()?logging::fileName():"",
                      millis(),ui::Gnss::utcEpoch(millis()),cap::evidenceCsvRow);
    bootStall("evidence csv",start); }
    if(evidencecsv::takeError()){storageWriteError=true;elog::event(elog::WARN,"csv","client/probe export stopped for this session: %s",evidencecsv::failReason());}
    poi::service(millis());
    {const uint32_t start=micros();pcap::service(millis());bootStall("pcap service",start);}
    cap::setRawCapture(pcap::active());
    if(poi::status(millis())==ui::PoiStatus::WriteError ||
       !strcmp(pcap::status(),"OPEN ERROR") || !strcmp(pcap::status(),"WRITE ERROR") || !strcmp(pcap::status(),"DAMAGED FILE"))storageWriteError=true;
#endif

    // Diagnostics to /diag.log: an SD write failure, once per occurrence, and
    // low-heap warnings at 40, 24 and 16 KB (each re-armed 8 KB above it) so a
    // slow leak leaves a fingerprint instead of just a silent reboot.
    if (logging::takeWriteError()){
        storageWriteError=true;
        elog::event(elog::ERR, "sd", "log write failed (card full or I/O error)");
    }
    if (logging::takeFileRestart())
        elog::event(elog::WARN, "sd", "log file shorter than written, continuing in %s",
                    logging::fileName());
    // The table-full backstop (dedup.h) firing means the rollover did not
    // keep up. Rare by design, so worth a line -- at most one per 30 s.
    {
        static elog::Gate fullGate;
        static uint32_t seenWifi = 0, seenBle = 0;
        const uint32_t dw = cap::tableDrops(), db = blescan::tableDrops();
        if ((dw != seenWifi || db != seenBle) && fullGate.allow(millis(), 30000)) {
            elog::event(elog::WARN, "cap", "table full: %lu Wi-Fi frames, %lu BLE adverts "
                        "from new devices dropped (%u/%u slots)",
                        (unsigned long)dw, (unsigned long)db,
                        (unsigned)cap::tableUse(), (unsigned)cap::tableCap());
            seenWifi = dw; seenBle = db;
        }
        // A probe chain past dedup::PROBE_LIMIT in an uncrowded table should
        // not happen under the keyed hash: it suggests BSSIDs chosen to
        // collide. The devices are still logged; this says someone tried.
        static elog::Gate longGate;
        static uint32_t seenLong = 0;
        const uint32_t lp = cap::longProbes() + blescan::longProbes();
        if (lp != seenLong && longGate.allow(millis(), 60000)) {
            elog::event(elog::WARN, "cap", "%lu inserts needed a probe chain over %u slots "
                        "at low occupancy (possible collision flood)",
                        (unsigned long)lp, (unsigned)dedup::PROBE_LIMIT);
            seenLong = lp;
        }
        static elog::Gate twinGate;
        static uint32_t seenTwin = 0, seenLost = 0;
        uint32_t td, tl, tst;
        cap::twinStats(td, tl, tst);
        if ((td != seenTwin || tl != seenLost) && twinGate.allow(millis(), 60000)) {
            elog::event(elog::WARN, "cap", "evil-twin checks under load: %lu deferred, "
                        "%lu lost (queue full), %lu dropped by a rollover",
                        (unsigned long)td, (unsigned long)tl, (unsigned long)tst);
            seenTwin = td; seenLost = tl;
        }
    }
    {
        static uint32_t lastHeapChk = 0;
        // 40 / 24 / 16 KB; re-armed after 60 s 8 KB up; one line per level per 10 min
        static elog::HeapWarn heapWarn;
        const uint32_t now = millis();
        if (now - lastHeapChk >= 5000) {
            lastHeapChk = now;
            const uint32_t freeK = ESP.getFreeHeap() >> 10;
            const uint32_t level = heapWarn.step(freeK, now);
            if (level)
                elog::event(elog::WARN, "heap", "low, %uKB free (under %uKB), largest block %uKB",
                            (unsigned)freeK, (unsigned)level,
                            (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) >> 10));
        }
    }
    // A loop iteration that took over 2 s: the UI, NMEA drain and mesh
    // assignments all stopped that long. At most one line a minute.
    {
        static elog::Gate stallGate;
        if (loopGap > 2000 && stallGate.allow(millis(), 60000))
            elog::event(elog::WARN, "loop", "stalled %lu ms, heap %uKB",
                        (unsigned long)loopGap, (unsigned)(ESP.getFreeHeap() >> 10));
    }

    // With nodes in the mesh the Core stops sweeping and holds the report
    // channel. Measured: a sweeping Core hears only 4% of what a node sends,
    // because it is on channel 1 for one dwell in twenty-one. Holding it
    // costs the Core's own sweep and buys every node's entire catch.
    {
        static bool camped = false;
        static meshlive::CampHold hold;
        // Camp the report/collection channel either when the CYD runs the mesh
        // itself and has nodes, or when coordinators are live and deliver their
        // batches there. With no coordinator this is exactly today's rule.
        // An open enrol window also parks the Core on the report channel: that is
        // where unassigned boards wait and where coordinators visit, so a
        // broadcast sent while sweeping would only land by luck.
        // And for CAMP_HOLD_MS after the last node goes (meshlive.h): a node
        // that went quiet reports on channel 1, and a sweeping Core is there one
        // dwell in twenty-one, so dropping the camp is what stranded them.
        const int  nodesNow = meshcore::count();
        const bool coordNow = collector::active(), enrolNow = enroll::active(millis());
        const bool want = meshlive::wantCamp(hold, nodesNow, coordNow, enrolNow, millis());
        // Camping only because of the hold-over: the one case whose end is
        // worth a diag line (an enrol window closing is not).
        static bool holdOnly = false;
        const bool wasHoldOnly = holdOnly;
        holdOnly = want && hold.held && nodesNow == 0 && !coordNow && !enrolNow;
        if (want != camped) {
            camped = want;
            cap::setCamp(want ? mesh::REPORT_CHAN : 0);
            Serial.printf("mesh: %s\n", want
                ? (meshcore::count() > 0
                       ? "nodes present -- core holding the report channel"
                   : collector::active()
                       ? "coordinator live -- holding the collection channel"
                       : enroll::active(millis())
                       ? "enrol window open -- core holding the report channel"
                       : "nodes gone -- core holding the report channel a while")
                : "no nodes -- core sweeping again");
            static elog::Gate sweepGate;
            if (!want && wasHoldOnly && sweepGate.allow(millis(), 60000))
                elog::event(elog::INFO, "mesh", "no node for %us, core sweeping again",
                            (unsigned)(meshlive::CAMP_HOLD_MS / 1000));
        }
        // A node aged out of the table (silent NODE_TIMEOUT_MS): which, and how
        // long it had been quiet. At most one line per 30 s.
        static elog::Gate goneGate;
        static uint32_t seenGone = 0;
        uint8_t tail[3]; uint32_t ageMs = 0;
        const uint32_t gone = meshcore::expiredCount(tail, ageMs);
        if (gone != seenGone && goneGate.allow(millis(), 30000)) {
            elog::event(elog::INFO, "mesh", "node %02X:%02X:%02X expired after %lus silent "
                        "(%lu expiries, %d nodes left)", tail[0], tail[1], tail[2],
                        (unsigned long)(ageMs / 1000), (unsigned long)gone, meshcore::count());
            seenGone = gone;
        }
    }

    // A default-constructed State, filled only from real sources. It used to
    // start from demoState(), which quietly left four invented values on the
    // glass -- uptime, battery, and an SD status claiming a card was present
    // with a log file name to match. Anything not filled below now shows its
    // honest default instead.
#if defined(UMBRAVOX_SCAN_ENGINE)
    // Loop-owned snapshot: leave stack room for nested rendering and SDK calls.
    // Reconstruct in place to preserve the old fresh-State semantics each pass,
    // without a full-sized automatic temporary or per-frame allocation.
    static ui::State s;
    new (&s) ui::State{};
#else
    ui::State s;
#endif
    s.uptimeS = millis() / 1000;

    // The animation clock. Driven by time, not by the frame counter: the
    // frame rate is not constant (an alert animating costs 32ms against a
    // steady 13ms), so a per-frame tick made the sweep visibly slow down
    // exactly when something interesting was on screen.
    //
    // Losing this is silent -- the dial simply freezes, with nothing logged
    // and nothing failing. It went missing when the device stopped borrowing
    // demoState(), which had been setting it.
    s.frame = millis() / 16;
    s.sdOk    = sdlog::present();
    s.sdWriteError=storageWriteError;
    s.packsSkipped = themeload::skipped();
#if defined(UMBRAVOX_V2)
    s.packsSkipped += v2dev::skipped();
#endif
    cap::fill(s, millis());
    blescan::fill(s, millis());
    meshcore::fill(s, millis());
#if defined(UMBRAVOX_V2)
    v2dev::fillMeshDemo(s);   // MESHDEMO n (bench only)
#endif
    s.coreCamping = cap::camping();
    s.coreChan    = s.chan;
    s.coreFrames  = cap::localFrames();
    s.meshHits    = cap::frames();
    // The CYD's own node table is empty once coordinators are live, so loss
    // is the worse of that and what the coordinators report for their clusters.
    {
        const uint8_t own = meshcore::lossPct(), cl = collector::maxLossPct();
        s.meshLossPct = own > cl ? own : cl;
        s.meshCoords  = (uint8_t)collector::count();
        s.meshCoordNodes = (uint16_t)collector::carriedNodes();
        s.netId       = mesh::netId;
        s.enrollSecs  = (uint8_t)enroll::secsLeft(millis());
    }
    s.coreFound   = cap::foundBy(0);

    // Declared before the dimmer, which needs the brightness and timeout
    // settings to decide anything.
    static ui::Nav nav;
    static ui::Settings set;
    static bool loaded = false;
    if (!loaded) {
        { const uint32_t t=micros(); prefs::load(set); bootStall("prefs load",t); }
        loaded = true;
        // Touch hit-testing reads the theme's geometry (dial, spectrum), and
        // the first navTouch runs before the draw-time apply below. Same
        // task, before any draw, so this is safe.
        pal::setTheme(set.theme);
        // The saved theme's clip and sounds are NOT read here any more: a pack with a big clip held boot for 2.5 to 3.6 s before the first
        // frame (field logs). The ordinary tick in the main loop reads them in slices once the screen is up.
        mesh::netId = prefs::netId(mesh::netId);   // NVS overrides the build default
        Serial.printf("mesh: network id %u%s\n", (unsigned)mesh::netId,
                      mesh::netId == 0 ? " (open -- ENROLL to make a private net)" : "");
    }
    if (consoleTheme >= 0) { set.theme = (uint8_t)consoleTheme; consoleTheme = -1; }   // THEME <n> from the console

    // tp was read at the TOP of the loop (before GPS/render); consumed here.

    // --- idle dimming ---------------------------------------------------
    //
    // Worth more than comfort on a night drive: with the panel dark there is
    // no reason to draw or blit, and that is ~13ms of every frame handed
    // back to packet capture.
    //
    // The touch that wakes the screen is swallowed rather than passed on. A
    // panel you cannot see is a panel you cannot aim at, so the first
    // contact should only ever mean "wake" -- otherwise reaching for a dark
    // screen navigates somewhere at random.
    static uint32_t lastTouchMs = 0;
    static bool     dimmed = false;
    static bool     wakeScreen = false;
    static uint8_t  pwmNow = 0;
    static bool     pwmInit = false;
    static bool     animDirtied = false;   // the animation overwrote the canvas

    if (wakeScreen) {
        wakeScreen = false;
        lastTouchMs = millis();
        dimmed = false;
    }

    const bool wasDimmed = dimmed;             // a contact now is a wake, not a tap
    bool tpDown = tp.down;
    if (tp.any) {
        if (dimmed) { tpDown = false; }        // this one only wakes
        lastTouchMs = millis();
#if (defined(WS_C5_35) || defined(WS_C5_28))
        lastContactMs = lastTouchMs;
#endif
        dimmed = false;
    }
#ifdef UMBRAVOX_SCAN_ENGINE
    if (engineadapter::frameLogOn()) { lastTouchMs = millis(); dimmed = false; }   // FRAMELOG: measuring needs a lit screen
#endif
    const uint16_t idleS = ui::IDLE_S[set.idleIdx % ui::IDLE_N];
    if (idleS && !dimmed && (millis() - lastTouchMs) > (uint32_t)idleS * 1000)
        dimmed = true;

    // Dim to a fraction of the chosen brightness rather than a fixed level,
    // so someone running at 3% does not get *brighter* when it dims.
    const uint8_t dimPct = idlemode::dimPercent(set.bright);
    const uint8_t brightPwm = (uint8_t)((uint32_t)set.bright * 255 / 100);
    const uint8_t dimPwm    = (uint8_t)((uint32_t)dimPct * 255 / 100);
    // The mode picks the dimmed level (OFF -> 0) and whether the dark panel
    // runs the animation; DIM reproduces the original numbers exactly.
    const idlemode::Plan ip = idlemode::plan(set.idleMode, dimmed, pwmNow,
                                             brightPwm, dimPwm, idleS != 0);
    const uint8_t wantPwm = ip.pwm;
    if (!pwmInit) { pwmNow = wantPwm; pwmInit = true; }
    if (pwmNow != wantPwm) {
        // Ramp rather than snap: a backlight that steps is startling in the
        // dark, and the fade costs nothing.
        const int step = 6;
        if (pwmNow < wantPwm) pwmNow = (uint8_t)(pwmNow + step > wantPwm ? wantPwm : pwmNow + step);
        else                  pwmNow = (uint8_t)(pwmNow - step < wantPwm ? wantPwm : pwmNow - step);
        setBacklight(pwmNow);
    }
    // plan() judged the ramp with last pass's pwmNow; the ramp may have
    // arrived just now, so re-judge with the current value (as before).
    const idlemode::Plan ipNow = idlemode::plan(set.idleMode, dimmed, pwmNow,
                                                brightPwm, dimPwm, idleS != 0);
    // The animation state machine runs every pass, dark or not, so every
    // exit (wake, mode change, timeout NEVER) is seen and forces a full
    // repaint -- the animation overwrote the canvas.
    static idlemode::AnimState animState;
    const bool animOn = ipNow.anim;
    const idlemode::Step animStep = idlemode::animStep(animState, animOn, millis());
    if (animStep.exit) animDirtied = true;
    // An exit that happens while still dark (mode changed to DIM/OFF) draws
    // one UI frame so the panel is not left showing the animation.
    const bool screenOff = ipNow.suspend && !animStep.exit;

#if defined(UMBRAVOX_SCAN_ENGINE)
    // Wake detection for the engine, computed BEFORE the screenOff early-return
    // below so an OFF/ANIM sleep (which returns early) is not missed. "Asleep"
    // covers DIM and the suspended OFF/ANIM states; the wake forces a full
    // native repaint in the draw block.
    static bool engPrevAsleep = false;
    const bool  engAsleepNow  = dimmed || screenOff;
    const bool  engWoke       = engPrevAsleep && !engAsleepNow;
    engPrevAsleep = engAsleepNow;
#endif

    // Nav consumes the touch before the screen sees it, so a swipe that
    // changes screens does not also land as a tap on the one arriving.
    ui::filesTick(nav, millis());          // the FILES confirm's clock, before navTouch
    const uint16_t rows = nav.screen == ui::SCR_FILES ? nav.filesN
                        : nav.screen == ui::SCR_ECHOES ? cap::echoCount()
                        : nav.screen == ui::SCR_OMENS ? alertlog::count()
                        : nav.filter == ui::F_LOCATED ? cap::locatedCount()
                        : nav.filter == ui::F_BLE ? blescan::sightCount()
                        : cap::sightCount(nav.filter == ui::F_5G);
    int visible = nav.screen == ui::SCR_FILES  ? ui::FILE_VIS
                      : nav.screen == ui::SCR_OMENS  ? ui::MAX_OMEN_ROWS
                      : nav.screen == ui::SCR_ECHOES ? ui::MAX_ECHO_ROWS : ui::ROWS;
#if defined(UMBRAVOX_SCAN_ENGINE)
    if(nav.screen==ui::SCR_OMENS)visible=uieng::omens(board::PANEL_W,board::PANEL_H).nRows;
    if(nav.screen==ui::SCR_FILES)visible=uieng::files(board::PANEL_W,board::PANEL_H).nRows;
    if(nav.screen==ui::SCR_ECHOES)visible=uieng::echoes(board::PANEL_W,board::PANEL_H).nRows;
    if(nav.screen==ui::SCR_CODEX)visible=uieng::codex(board::PANEL_W,board::PANEL_H).nRows;
#endif
#if defined(UMBRAVOX_V2)
    if((nav.screen==ui::SCR_CODEX||nav.screen==ui::SCR_ECHOES||nav.screen==ui::SCR_OMENS||nav.screen==ui::SCR_FILES)&&v2dev::listRows()>0)visible=v2dev::listRows();   // the theme's list rows
#endif
    nav.maxScroll = (int16_t)(rows > visible ? rows - visible : 0);
    bool switched;
#if defined(UMBRAVOX_SCAN_ENGINE)
    {
        // The engine composes EVERY screen natively; its status strip and side
        // controls lie OUTSIDE the 2x canvas, where touch::read leaves
        // down=false -- so hit-test in PANEL coordinates on any in-bounds
        // contact, not tp.down. The wake tap (wasDimmed) is suppressed, and the
        // sampler owns edges and retains completed taps. Routing goes through
        // uinav::Router inside the adapter and writes nav/set.
        if (wasDimmed) engineadapter::cancelInput();
        switched = engineadapter::dispatchTouch(nav, set, s);
        engineadapter::serviceSettings();
#if defined(UMBRAVOX_V2)
        if (v2dev::tick(nav, millis())) switched = true;   // the start screen, then the 3 s way out
        if (v2dev::rebootWanted()) rebootNow(set);           // THEMES > USE: the new choice loads at boot
#endif
    }
#else
    switched = ui::navTouch(nav, set, tpDown, tp.x, tp.y);
#endif

    // ORIENTATION: the panel turns the moment the setting does (the ORIENT
    // row's tap, or the stored value on the first pass -- the panel came up
    // landscape in setup()). Here, in the drawing task, between frames.
    static uint8_t shownOrient = ui::ORIENT_LANDSCAPE;
    bool orientChanged = false;
    if (set.orient != shownOrient) {
        applyOrientation(set.orient);
        shownOrient = set.orient;
        orientChanged = true;
    }

    // Push settings to the hardware only when they actually move: changing
    // the BLE duty restarts the scanner, so doing it every frame would mean
    // never scanning at all.
    if(discoveryRequested>=0){set.activeDiscovery=discoveryRequested;discoveryRequested=-1;}
    if(dwellRequested>=0){set.dwellMs=dwellRequested;dwellRequested=-1;}
    consoleDwell=set.dwellMs;
    static ui::Settings applied;
#if defined(UMBRAVOX_SCAN_ENGINE)
    if(set.pcapEnabled!=applied.pcapEnabled){
        if(set.pcapEnabled){if(pcap::start() && !cap::setRawCapture(true))pcap::stop();}
        else {pcap::stop();cap::setRawCapture(false);}
    }
    set.pcapEnabled=pcap::active()?1:0;
#endif
    // Active discovery is held off while a session records (discoverypolicy.h);
    // the saved setting is left alone and applies again after STOP.
    static uint8_t appliedDiscovery = 0;
    const uint8_t discoveryNow = discoverypolicy::effective((uint8_t)(set.activeDiscovery ? 1 : 0), logging::wantsActive());
    if(discoveryNow!=appliedDiscovery){cap::setActive(discoveryNow);blescan::setActive(discoveryNow);appliedDiscovery=discoveryNow;}
    meshcore::setTiming(set.meshProfile,set.nodeDwellMs,discoveryNow);
    if (set.dwellMs != applied.dwellMs) cap::setDwell(set.dwellMs);
    if (set.bands   != applied.bands)   cap::setBands(set.bands);
    if (set.bleDuty != applied.bleDuty) blescan::setDuty(set.bleDuty);
    if (set.bleBridge != applied.bleBridge) {
        blebridge::setMode(set.bleBridge);
        set.bleBridge=blebridge::mode(); // failed startup must not leave a false ON label
    }
    applied = set;
    { const uint32_t t=micros(); prefs::tick(set, millis()); bootStall("prefs tick",t); }

    // AUTO LOG's latch lives for this boot: a reboot is what clears a STOP.
    static autolog::Latch autoLatch;

    if (nav.logToggleRequested) {
        const bool wasWanted = logging::wantsActive();
#if defined(UMBRAVOX_SCAN_ENGINE)
        if (!logging::saving()) {
            if (logging::state() == logging::IDLE) logging::start(millis(), ui::Gnss::utcEpoch(millis()));
            else logging::requestStop(millis());
        }
#else
        logging::toggle(millis(), ui::Gnss::utcEpoch(millis()));
#endif
        prefs::setLogging(logging::wantsActive());
        // A tap that ended a session is the owner's STOP: AUTO LOG must not
        // start another this boot (until the setting is turned OFF and ON).
        if (wasWanted && !logging::wantsActive()) autolog::noteManualStop(autoLatch);
        nav.logToggleRequested = false;
    }

    // FILES: scan on opening; delete what YES asked for (re-checked by name);
    // rescan when the session's file changes under the screen.
    if (nav.screen == ui::SCR_FILES) {
        // Freeze identity before a requested rescan can reorder the list.
        char deleteName[ui::FILE_NAME_MAX]{};
        if(nav.fileDeleteRequested && files::L && nav.fileDeleteIdx>=0 && nav.fileDeleteIdx<files::L->n)
            snprintf(deleteName,sizeof deleteName,"%s",files::L->rows[nav.fileDeleteIdx].name);
        if (nav.filesScanRequested) {
            nav.filesScanRequested = false;
            files::scan(nav);
        }
        if (nav.fileDeleteRequested) {
            nav.fileDeleteRequested = false;
            const bool ok = files::remove(deleteName);
            nav.fileDeleteIdx = -1;
            files::scan(nav);
            ui::filesResult(nav, ok, millis());
        }
        if (!(files::activeSeen==activeCaptureFiles())) files::scan(nav);
        files::refreshActive(nav);
    } else {
        nav.filesScanRequested = nav.fileDeleteRequested = false;
    }

    if (nav.enrollRequested) {
        nav.enrollRequested = false;
        enroll::open(millis());
    }
    if (nav.resetNetRequested) {
        nav.resetNetRequested = false;
        enroll::reset(millis());
    }

    bool resetThisLoop = false;
    if (nav.resetRequested) {
        nav.resetRequested = false;
        resetThisLoop = true;
        logging::resetTables(logwire::resetAll, millis(), ui::Gnss::utcEpoch(millis()));
        alertlog::clear();
        Serial.println("counters cleared");
    }

    // AUTO LOG (device/autolog.h): start exactly as START does once the fix
    // has held, unless the owner stopped it this boot, there is no card, or a
    // roll/RESET is under way. Logging policy only: nothing is transmitted.
    {
        autolog::Inputs ai;
        ai.enabled       = set.autoLog == 1;
        ai.logging       = logging::wantsActive();
        ai.cardPresent   = sdlog::present();
        ai.fixFresh      = ui::Gnss::fresh(millis());
        ai.transitioning = resetThisLoop || logging::transitioning();
        ai.nowMs         = millis();
        if (autolog::step(autoLatch, ai)) {
            logging::start(millis(), ui::Gnss::utcEpoch(millis()));
            prefs::setLogging(logging::wantsActive());
            elog::event(elog::INFO, "log", "auto-started on GPS fix");
        }
    }

    // Alerts: take the strongest recent hit from either radio that clears
    // the confidence floor. The card fades rather than latching, so one on
    // the glass means the thing is still in range.
    if (pollConsole()) rebootNow(set);

    constexpr uint32_t ALERT_MS = 6000;
    ui::AlertRec historyAlert;bool haveHistoryAlert=false;
    uint32_t alertEpisode = 0;          // the repeat table's episode for a shown alert; 0 for TEST
    s.alertActive = false;
    if (alertlog::takeLiveTestRequest()) { testStep = 0; testAt = millis(); }   // the OMENS test button: same sequence as the console TEST
    if (testAlert(s, millis())) {
        // a test alert is up; leave it alone
    } else if (set.alertMin != ui::CONF_OFF) {
        // Both radios' latest alert, newest first. The history gets the newest, as before; the takeover shows the
        // first one the repeat table lets through (ui/alert_repeat.h), so a quiet camera does not hide a due drone.
        ui::AlertRec w, b, cand[2];
        int nc = 0;
        const uint32_t now = millis();
        const bool hw = cap::lastAlert(w) && w.conf >= set.alertMin && (int32_t)(now - w.atMs) < (int32_t)ALERT_MS;
        const bool hb = blescan::lastAlert(b) && b.conf >= set.alertMin && (int32_t)(now - b.atMs) < (int32_t)ALERT_MS;
        if (hw && hb) { const bool bNewer = (int32_t)(b.atMs - w.atMs) > 0; cand[0] = bNewer ? b : w; cand[1] = bNewer ? w : b; nc = 2; }
        else if (hw) { cand[0] = w; nc = 1; }
        else if (hb) { cand[0] = b; nc = 1; }
#if defined(UMBRAVOX_SCAN_ENGINE)
        alertrepeat::Table* const table = engineadapter::alertRepeatTable();   // PSRAM; null without a frame: show all
#else
        static alertrepeat::Table staticTable;                                  // no engine adapter: ~0.8 KB of .bss
        alertrepeat::Table* const table = &staticTable;
#endif
        if (nc) { historyAlert = cand[0]; haveHistoryAlert = true; }
        alertrepeat::prioritise(cand, nc);   // a follow alert (6 s) first, so a refreshed camera cannot mask it
        // Stop at the first one shown: asking the table about the other would mark it shown (its cooldown would run
        // although it never reached the screen) and make it the one a tap dismisses.
        for (int i = 0; i < nc && !s.alertActive; i++) {
            alertrepeat::Verdict v;
            if (table) v = table->see(cand[i], now, set.alertRepeat);
            else { v.show = true; }
            if (!v.show) continue;
            const ui::AlertRec& best = cand[i];
            s.alertActive = true;
            s.alertThreat = best.threat;
            s.alertConf   = best.conf;
            alertEpisode  = v.episode;
            if (best.threat == ui::TH_DRONE && v.repeat)
                alertrepeat::reason(s.alertWhy, sizeof s.alertWhy, ui::TH_DRONE, (uint32_t)(now - v.firstMs) / 60000u);
            else if (best.threat == ui::TH_FOLLOW && best.minutes > 0)
                alertrepeat::reason(s.alertWhy, sizeof s.alertWhy, ui::TH_FOLLOW, best.minutes);
            else
                for (int k = 0; k < 19 && best.why[k]; k++) s.alertWhy[k] = best.why[k];
            for (int k = 0; k < ui::SSID_MAX; k++)      s.alertName[k] = best.name[k];
        }
    }

    // Age the alert so the card can animate. The clock restarts only when
    // the alert is actually a different one -- a device that keeps being
    // seen holds its card steady rather than re-striking every frame.
    {
        static uint8_t  lastThreat = 0;
        static char     lastName[ui::SSID_MAX] = {0};
        static uint32_t startedAt = 0;
        static uint32_t lastEpisode = 0;
        if (s.alertActive) {
            // A new episode (ui/alert_repeat.h) is a new alert even for the same device: a drone's 20-min re-alert
            // and a follow re-alert ring and wake like the first. TEST has no episode: its threat or name decides.
            const bool fresh = alertEpisode ? alertEpisode != lastEpisode
                                            : (s.alertThreat != lastThreat || strncmp(s.alertName, lastName, sizeof lastName));
            if (fresh) {
                lastEpisode = alertEpisode;
#if defined(UMBRAVOX_SCAN_ENGINE)
                engineadapter::alertNewEpisode();
#endif
                startedAt  = millis();
                lastThreat = s.alertThreat;
                snprintf(lastName, sizeof lastName, "%s", s.alertName);

                // Wake the panel. Dim-on-idle suspends the whole UI, which
                // meant an alert raised while the screen was dark was drawn
                // nowhere and seen by nobody -- the feature silently undid
                // the one thing the device exists to do.
                //
                // Only a *new* alert wakes it: the same camera re-detected
                // every few seconds would otherwise hold the screen on for
                // as long as you were parked beside it.
                wakeScreen = true;
                sound::alertFor(set.theme, s.alertConf, set.sound);              // one beep pattern per level; a no-op off the Waveshare
            }
            const uint32_t a = millis() - startedAt;
            s.alertAge = (uint16_t)(a > 60000 ? 60000 : a);
        } else {
            lastThreat = 0;
            lastName[0] = 0;
            lastEpisode = 0;
        }
    }

    if (s.alertActive && testStep < 0 && haveHistoryAlert) {
        const ui::Gnss::Fix& fx = ui::Gnss::fix();
        alertlog::push(historyAlert, millis(), ui::Gnss::utcEpoch(millis()),
                       ui::Gnss::fresh(millis()), fx.lat7, fx.lon7);
    }

    s.set    = set;
    s.screen = nav.screen;
    s.filter = nav.filter;
    const auto& scans=discovery::metrics();const auto bridgeStats=blebridge::stats();
    s.localDiag={};s.localDiag.valid=true;s.localDiag.active=set.activeDiscovery;s.localDiag.dwellMs=set.dwellMs;
    s.localDiag.started=scans.started;s.localDiag.completed=scans.completed;s.localDiag.failed=scans.failed;s.localDiag.omitted=scans.omitted;
    s.localDiag.bridgeMode=bridgeStats.mode;s.localDiag.connected=bridgeStats.connected;s.localDiag.streaming=bridgeStats.streaming;
    s.localDiag.bridgeQueued=bridgeStats.queued;s.localDiag.rxDrops=bridgeStats.rxDrops;s.localDiag.txRetries=bridgeStats.txRetries;
    s.meshPage=nav.meshPage;
    s.detailPage=nav.detailPage;
#if defined(UMBRAVOX_SCAN_ENGINE)
    snprintf(s.pcapStatus,sizeof s.pcapStatus,"%s",pcap::status());s.pcapDrops=pcap::dropped();
#endif
    s.scroll = nav.scroll;
    s.setPage = nav.setPage;
    if (nav.screen == ui::SCR_CODEX) {
#if defined(UMBRAVOX_SCAN_ENGINE)
        const int total=nav.filter==ui::F_LOCATED?cap::locatedCount():nav.filter==ui::F_BLE?blescan::sightCount():cap::sightCount(nav.filter==ui::F_5G);
        int per=uieng::codex(board::PANEL_W,board::PANEL_H).nRows;
#if defined(UMBRAVOX_V2)
        if(v2dev::listRows()>0)per=v2dev::listRows();   // the theme's list rows (a drag can stop between pages)
#endif
        nav.scroll=uiproj::pageOffset(total,nav.scroll,per);
        s.scroll=nav.scroll;
#endif
        if (nav.filter == ui::F_BLE) blescan::fillSights(s,nav.scroll);
        else cap::fillSights(s,nav.scroll,nav.filter==ui::F_5G,nav.filter==ui::F_LOCATED);
    } else if (nav.screen == ui::SCR_ECHOES) {
#if defined(UMBRAVOX_SCAN_ENGINE)
        int per=uieng::echoes(board::PANEL_W,board::PANEL_H).nRows;
#if defined(UMBRAVOX_V2)
        if(v2dev::listRows()>0)per=v2dev::listRows();   // the theme's list rows: the echo window holds that many
#endif
        nav.scroll=uiproj::pageOffset(cap::echoCount(),nav.scroll,per);s.scroll=nav.scroll;
#endif
#if defined(UMBRAVOX_SCAN_ENGINE)
        cap::fillEchoes(s, nav.scroll, millis(),per);
#else
        cap::fillEchoes(s, nav.scroll, millis());
#endif
    } else if (nav.screen == ui::SCR_OMENS) {
#if defined(UMBRAVOX_V2)
        // The fill holds ui::MAX_OMEN_ROWS (the omens.rows window, so every theme's rows); v2proj::omens keeps the
        // theme's listRows(). An offset past the end (alerts expired) is the runner's: takeScroll pulls it back.
#endif
        alertlog::fill(s, nav.scroll, millis());
        s.omenScroll = nav.scroll;
    } else if (nav.screen == ui::SCR_DOMAIN) {
        const ui::Gnss::Fix& fx = ui::Gnss::fix();
        int mapRadius=ui::MAP_R;
        int mapRange=ui::RANGES[nav.rangeIdx % ui::RANGE_N];
#if defined(UMBRAVOX_SCAN_ENGINE)
        mapRadius=domr::radarGeom(uieng::domain(board::PANEL_W,board::PANEL_H).map).r;
#if defined(UMBRAVOX_V2)
        if(v2dev::mapRadius()>0)mapRadius=v2dev::mapRadius();   // the theme's map block (the plots' cache follows the radius)
#endif
        mapRange=domr::rangeAt(nav.rangeIdx);
        cap::fillSights(s,0,false,true); // same located Wi-Fi scope as DOMAIN's map
#endif
        s.nTrack=0;
        cap::fillPlots(s, mapRange,
                       fx.lat7, fx.lon7, ui::Gnss::fresh(millis()), mapRadius);
        if (ui::Gnss::fresh(millis())) {
            const float latDeg = (float)fx.lat7 / 1e7f;
            const float mLat = 111320.0f;
            const float mLon = 111320.0f * cosf(latDeg * 3.14159265f / 180.0f);
            const float pxPerM = (float)mapRadius / (float)s.rangeM;
            int n = 0;
            for (int i = 0; i < gpstrack::count() && n < ui::MAX_TRACK; i++) {
                int32_t la, lo;
                if (!gpstrack::sample(i, la, lo)) continue;
                const int px = (int)lrintf(((float)(lo - fx.lon7) / 1e7f) * mLon * pxPerM);
                const int py = (int)lrintf(-((float)(la - fx.lat7) / 1e7f) * mLat * pxPerM);
                if (px * px + py * py > mapRadius * mapRadius) continue;
                s.track[n].dx = (int16_t)px;
                s.track[n].dy = (int16_t)py;
                n++;
            }
            s.nTrack = (uint8_t)n;
        }
    } else if (nav.screen == ui::SCR_FILES) {
        if (files::L) {
#if defined(UMBRAVOX_SCAN_ENGINE)
#if defined(UMBRAVOX_V2)
            int fileRows=uieng::files(board::PANEL_W,board::PANEL_H).nRows;
            if(v2dev::listRows()>0)fileRows=v2dev::listRows();   // the theme's list rows
            ui::filesPublish(s,nav,*files::L,fileRows);
            // The theme's rows are keyed by nav.scroll + row (plan decision 3): keep it the clamped offset they show.
            if(v2dev::listRows()>0)nav.scroll=s.fileScroll;
#else
            ui::filesPublish(s,nav,*files::L,uieng::files(board::PANEL_W,board::PANEL_H).nRows);
#endif
#else
            ui::filesPublish(s,nav,*files::L);
#endif
        }
    } else if (nav.screen == ui::SCR_DETAIL) {
#if defined(UMBRAVOX_SCAN_ENGINE)
        bool ble=false;uint8_t mac[6];
        s.detail=ui::Detail{};
        if(uiproj::decodeContactKey(nav.detailKey,ble,mac)) {
            if(ble)blescan::fillDetailByAddress(s,mac,millis());
            else {
                cap::fillDetailByAddress(s,mac,millis());
                if(nav.detailPage==2){cap::fillClients(s,nav.clientOffset,uieng::detailClients(board::PANEL_W,board::PANEL_H).nRows,millis());nav.clientOffset=s.clients.offset;}
            }
        }
#else
        if (nav.filter == ui::F_BLE) blescan::fillDetail(s, nav.selected, millis());
        else cap::fillDetail(s, nav.selected, nav.filter == ui::F_5G, millis());
#endif
    }

    s.touchDown = tpDown;
    s.touchX    = tp.x;
    s.touchY    = tp.y;

    // Report every press once, with the raw values -- the mapping below is a
    // first guess from the board's calibration constants and needs a finger
    // to confirm the axis order and inversion.
    static bool wasDown = false;
    if (tp.down && !wasDown)
        Serial.printf("TOUCH raw x=%4u y=%4u z=%4u  ->  canvas %3d,%3d\n",
                      tp.rawX, tp.rawY, tp.z, tp.x, tp.y);
    wasDown = tp.down;

    const bool live = ui::Gnss::fresh(millis());
    s.gpsFix = live;
    // Why a fix was lost, for diag.log: quality-0 GGAs mean the receiver lost
    // the sky; checksum failures mean sentences were mangled (a stall or the
    // wiring); neither means GGAs simply stopped arriving. One line per loss,
    // at most one per 30 s.
    {
        static bool wasLive = false;
        static uint32_t q0At = 0, badAt = 0;
        static elog::Gate lostGate;
        if (live && !wasLive) { q0At = ui::Gnss::qualZero(); badAt = ui::Gnss::bad(); }
        if (!live && wasLive && lostGate.allow(millis(), 30000))
            elog::event(elog::INFO, "gps", "fix lost: %lu quality-0 GGAs, %lu bad NMEA lines "
                        "while it was held",
                        (unsigned long)(ui::Gnss::qualZero() - q0At),
                        (unsigned long)(ui::Gnss::bad() - badAt));
        wasLive = live;
    }
    s.sats   = live ? ui::Gnss::fix().used : 0;

    // Feed the position history that dates node reports.
    gpstrack::push(millis(), live, ui::Gnss::fix().lat7, ui::Gnss::fix().lon7);

    // One CSV row per interval to /perf.csv -- here, before the dark-screen
    // branch below, so intervals spent with the screen off are logged as well.
    // logState is rebuilt from zero every pass and normally set further down, after the REC toggle; the
    // perf row needs it now, or its rec column reads 0 for the whole recording (field logs, Nov 2026).
    s.logState = (uint8_t)logging::state();
    perflog::tick(millis(), s, screenOff);

    // Nothing to look at: skip draw and blit entirely and give the time to
    // the radio. The next wake forces a full repaint, because every screen's
    // dirty tracking has been standing still.
    if (screenOff) {
        static bool     said = false;
        static uint32_t lastLog = 0;
        if (!said) { said = true; Serial.println("screen: dark, UI suspended"); }

        // Yield. Without the draw and blit this loop runs about 5700 times a
        // second, which is 80x more often than anything here needs and
        // starves the WiFi task of scheduling. 5ms is still 200Hz of touch
        // polling -- far faster than a finger.
        delay(5);

#if defined(UMBRAVOX_SCAN_ENGINE)
        // A SCAN restoration queued by an external paint (animStep.exit while
        // the panel is still dark) is sliced, so the pass that queued it leaves
        // most rows unpainted and this early-return would skip the rest. The
        // scheduler's pending() is the latched obligation; drain it over these
        // suspended passes in bounded slices -- no NEW snapshot started asleep,
        // and never while the animation owns the panel -- until coverage
        // completes, then quiet suspension resumes on its own.
        if (scanpres::serviceWhileSuspended(engineadapter::pending(), animOn)) {
            const uint32_t renderStart=micros();
            engineadapter::service(/*budgetStrips*/4);
            bootStall("engine suspend service",renderStart);
        }
#endif

        // ANIM: a dot breathing at <= 2 fps, one small blit per frame. On
        // entry the whole canvas is blanked and blitted once; after that
        // only the dot's own rectangle(s) are touched. (The enter/exit
        // decision itself runs every pass, above.)
        if (animOn) {
            if (animStep.enter) {
                // The canvas is smaller than the panel on the Waveshare (320x240 doubled, in a 480x320 panel):
                // blank the whole glass, or the border keeps the last UI frame around the animation.
                gfx->fillScreen(pal::VOID);
                canvas.clear(pal::VOID);
                const ui::Rect all{0, 0, canvas.w, canvas.h};
                blitRect(canvas.px, all);
            }
            if (animStep.draw) {
                const idlemode::Dirty d = idlemode::drawFrame(canvas, animStep.frame, animStep.prev,
                                                              pal::VOID, pal::WITCH_HI,
                                                              canvas.h > canvas.w);
                for (int k = 0; k < d.n; k++) {
                    const ui::Rect ur{d.r[k].x, d.r[k].y, d.r[k].w, d.r[k].h};
                    blitRect(canvas.px, ur);
                }
            }
        }

        // Log on a clock, not a frame count: frame counts mean something
        // different on each side of this branch.
        if (millis() - lastLog >= 10000) {
            lastLog = millis();
            logf("[dark] wifi %4u  hits %u  deauth %u  heap %u\n",
                 (unsigned)cap::uniques(), (unsigned)cap::frames(),
                 (unsigned)cap::deauths(), (unsigned)ESP.getFreeHeap());
        }
        frame++;
        return;
    }
    { static bool said = false; (void)said; }

    // Publish the logging session for the footer, after any toggle above.
    s.logState = (uint8_t)logging::state();
    s.discoveryPaused = s.set.activeDiscovery && !discoverypolicy::effective(1, logging::wantsActive());
    {   // a line in the diag log whenever wardrive logging starts, stops or loses its card, so a long run can be read afterwards
        static int8_t prevLog = -1;
        if (prevLog != (int8_t)s.logState) {
            static const char* const nm[] = { "idle (not recording)", "recording", "no card" };
            elog::event(elog::INFO, "rec", "wardrive logging: %s", s.logState < 3 ? nm[s.logState] : "?");
            prevLog = (int8_t)s.logState;
            perflog::flush();      // up to three rows wait in RAM; write them now so a stop followed by a reset loses none
        }
    }
    memset(s.logName, 0, sizeof s.logName);
    strncpy(s.logName, logging::fileName(), sizeof s.logName - 1);

    // The palette and the dial geometry are the theme. Apply it before
    // anything draws, and repaint everything when it changes -- the dirty
    // regions of the old theme say nothing about the new one.
    //
    // This runs here, in the task that draws, and nowhere else: the palette
    // globals are plain uint16_t with no atomics, so setTheme must never be
    // called from a touch handler or another thread mid-draw. navTouch only
    // edits `set`; the change takes effect here, at the top of the next draw.
    static uint8_t lastTheme = 0xFF;
    bool themeChanged = false;
    themeload::tick(s.set.theme, millis());       // a pack's clip and sounds are read once its theme has stayed selected
    if (lastTheme != s.set.theme) {
        pal::setTheme(s.set.theme);
        lastTheme = s.set.theme;
        themeChanged = true;
    }
#if defined(UMBRAVOX_SCAN_ENGINE)
    // Engine: compose the whole board-sized panel natively in bounded
    // strips and skip the 2x canvas path entirely for this screen. The scene is
    // snapshotted + committed once per frame (stable across the sliced redraw);
    // the transfer is sliced so capture keeps the CPU between slices.
    {
        // The engine owns the whole panel for EVERY screen now: snapshot+commit
        // a stable frame, service one bounded slice, and return before the
        // legacy canvas path. (That path still compiles for NM / the default WS
        // build; it is simply never reached here.)
        static uint8_t engPrev = 0xFF;
        // animStep.exit can set animDirtied while still dimmed (an ANIM->DIM/OFF
        // mode change): engWoke is false then, but the animation overwrote the
        // panel, so this external paint must force a full native repaint even
        // for an unchanged scene -- and the flag is consumed here.
        const bool extPaint = animDirtied;
        if (extPaint) engineadapter::invalidatePanel();
        if (switched || engPrev != nav.screen) engineadapter::enter(nav.screen);  // entry / screen change
        else if (engWoke)                      engineadapter::wake();             // incl. OFF/ANIM wake
        else if (extPaint)                     engineadapter::enter(nav.screen);  // external paint while dark
        else if (themeChanged)                 engineadapter::themeChanged();
        if (extPaint) animDirtied = false;     // consumed in the engine path
        if (!engineadapter::pending()) {       // snapshot+commit a fresh, stable frame
            scanr::GnssFix gf;
            const ui::Gnss::Fix& fx = ui::Gnss::fix();
            gf.valid = fx.valid; gf.mode = ui::Gnss::status().mode;
            gf.sats  = fx.used;  gf.ageMs = millis() - fx.atMs;
            const scanr::Rec rc = logging::saving() ? scanr::Rec::Saving
                                : logging::state() == logging::ACTIVE  ? scanr::Rec::On
                                : logging::state() == logging::NO_CARD ? scanr::Rec::NoCard
                                : logging::lastStopLoss() ? scanr::Rec::Incomplete
                                :                                        scanr::Rec::Off;
#if defined(WS_C5_35) || defined(WS_C5_28)
            const uint32_t pmuStart=micros();
            const pmu::Batt b = pmu::read(millis());
            bootStall("pmu read",pmuStart);
#else
            // NM has no battery sensing; never fabricate a charge level.
            struct { bool ok=false,cell=false,charging=false; int pct=0; } b;
#endif
            { const uint32_t _s = micros(); engineadapter::snapshot(nav, s, gf, rc, b.ok && b.cell, (int)b.pct, millis(), b.ok, b.charging); bootStall("engine snapshot", _s); }
        }
        const uint32_t tD = millis();
        const uint32_t renderStart=micros();
        engineadapter::service(/*budgetStrips*/4);       // one bounded slice this loop
        bootStall("engine service",renderStart);
        engineadapter::sampleCapture(cap::frames(), cap::uniques(), blescan::adverts());
        { engineadapter::FrameRec fr;
          if (engineadapter::takeFrame(fr)) { char b[72];
            if (fr.screen == (int8_t)uinav::Screen::Scan) { scanframe::formatFrm(b, sizeof b, fr.drawn, fr.pushed, fr.us, fr.gapMs, fr.alert); Serial.println(b); }
            if (fr.v2) { scanframe::formatFv2(b, sizeof b, fr.screen, fr.drawn, fr.composeUs); Serial.println(b); } } }
        perflog::frame(millis() - tD, 0);

        static uint32_t engLogAt = 0;
        if (millis() - engLogAt >= 10000) {
            const uint32_t iv = millis() - engLogAt; engLogAt = millis();
            const scanpres::PresentMetrics& m = engineadapter::metrics();
            logf("[eng] fr %u sl %u compose %luus xfer %luus maxsl %luus rpm %lu diff %luus entry %lums gap %lums wifi %lu ble %lu\n",
                 (unsigned)m.frames, (unsigned)m.slices,
                 (unsigned long)m.composeUs, (unsigned long)m.transferUs,
                 (unsigned long)m.maxSliceUs, (unsigned long)m.renderPerMille(iv),
                 (unsigned long)m.diffUs,(unsigned long)m.entryMaxMs,(unsigned long)loopGapMax,
                 (unsigned long)m.capFrames,(unsigned long)m.bleReports);
#if defined(WS_C5_35) || defined(WS_C5_28)
            logf("[dma] on %d setup %d align %lu blocks %lu stalls %lu\n", (int)paneldma::ready(), paneldma::setupError(), (unsigned long)paneldma::alignment(), (unsigned long)paneldma::blocks(), (unsigned long)paneldma::stalls());
#endif
            loopGapMax=0;
            uint32_t gap, missed, dropped;
            touch::samplingStats(gap, missed, dropped);
            logf("[touch] maxgap %lums deadline-misses %lu dropped %lu\n",
                 (unsigned long)gap, (unsigned long)missed, (unsigned long)dropped);
            logf("[mem] internal %u min %u largest %u dma %u psram %u loop-stack %u bytes\n",
                 (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA),
                 (unsigned)ESP.getFreePsram(),
                 (unsigned)(uxTaskGetStackHighWaterMark(nullptr) * sizeof(StackType_t)));
            engineadapter::clearMetrics();
        }
        engPrev = nav.screen;
        // Drain observed press events after presentation too. A full tap during
        // composition survives in the sampler queue even when the finger is up.
        if (!wasDimmed) engineadapter::dispatchTouch(nav, set, s);
        // If that post-render dispatch navigated, establish the new screen's
        // entry THIS pass rather than next loop. Otherwise next loop's
        // top-of-loop sample would dispatch against a screen whose entry has not
        // run (the composed screen is still the old one) -- an ordering hazard.
        // engPrev is this pass's rendered screen, so a post-render navigation
        // shows as a difference here; the new screen's strips render next pass.
        if (nav.screen != engPrev) { engineadapter::enter(nav.screen); engPrev = nav.screen; }
        frame++;
        return;
    }
#endif
    // One dispatcher for both orientations (ui/draw.h): the landscape screens
    // as they were, or their portrait layouts and placeholders.
    ui::drawScreen(canvas, s, &dirty);

    // A screen change invalidates every region the outgoing screen reported.
    // The incoming one has its own first-frame logic, but it has already run
    // for this frame, so force the repaint here.
    static bool justWoke = true;
    // Load-bearing coupling: every screen keeps its own `prev` (ui::prevState) /
    // `static bool first` for dirty tracking, and those mean nothing across a
    // theme change. That is safe only because the theme can change solely
    // while ASPECT is on screen, so the user always leaves via a screen
    // switch, and `switched` forces this full blit, which clears the other
    // screens' stale dirty state. A future navigation path that changes the
    // theme or leaves ASPECT without setting `switched` will show leftover
    // pixels from the old theme.
    // An orientation switch is the same kind of event: it also resets every
    // screen's prev State (applyOrientation), so it may happen on any screen.
    if (switched || justWoke || themeChanged || animDirtied || orientChanged) {
        animDirtied = false;
        dirty.clear();
        dirty.add(0, 0, canvas.w, canvas.h);
        justWoke = false;
    }
    if (screenOff) justWoke = true;
    const uint32_t tDraw = millis();

    uint32_t pushed = 0;
    for (int i = 0; i < dirty.n; i++) {
        blitRect(canvas.px, dirty.r[i]);
        pushed += (uint32_t)dirty.r[i].w * dirty.r[i].h;
    }
#if (defined(WS_C5_35) || defined(WS_C5_28))
    stripTick(millis());
#endif
    const uint32_t tBlit = millis();
    perflog::frame(tDraw - t0, tBlit - tDraw);

    if ((frame % 30) == 0) {
        logf("f%-5u [%s] draw %2u blit %2u ms | wifi %4u/%-4u (2.4 %u, 5 %u) "
             "%u fr ch%-3d %s | ble %4u/%-6u | gps %s %2d sv | touch %s | "
             "alert %s %s | mesh %dn %ur %u%%lost | hits %u rem %u | heap %u\n",
             (unsigned)frame,
             nav.screen == ui::SCR_CODEX   ? "codex"
             : nav.screen == ui::SCR_DETAIL ? "detal"
             : nav.screen == ui::SCR_ECHOES ? "echos"
             : nav.screen == ui::SCR_GRIMOIRE ? "grim "
             : nav.screen == ui::SCR_OMENS  ? "omens"
             : nav.screen == ui::SCR_DOMAIN ? "domn "
             : nav.screen == ui::SCR_MESH   ? "mesh "
             : nav.screen == ui::SCR_ATTUNE ? "tune "
            : nav.screen == ui::SCR_ASPECT ? "aspct"
             : nav.screen == ui::SCR_FILES  ? "files" : "scan ",
             (unsigned)(tDraw - t0), (unsigned)(tBlit - tDraw),
             (unsigned)cap::uniques(), (unsigned)cap::tableCap(),
             (unsigned)s.nets24, (unsigned)s.nets5,
             (unsigned)cap::frames(), (int)s.chan,
             s.on5 ? "5G " : "2.4",
             (unsigned)blescan::uniques(), (unsigned)blescan::adverts(),
             live ? "FIX" : "---", (int)s.sats,
             tp.down ? "DOWN" : "up  ",
             s.alertActive ? ui::threatName(s.alertThreat) : "-",
             s.alertActive ? ui::confName(s.alertConf) : "",
             meshcore::count(), (unsigned)meshcore::reportsRx(),
             (unsigned)meshcore::lossPct(),
             (unsigned)cap::frames(),
             (unsigned)(cap::frames() - cap::localFrames()),
             (unsigned)ESP.getFreeHeap());
    }
    frame++;
}
