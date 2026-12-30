// Everything a screen is allowed to know about the world.
//
// The UI draws this struct and nothing else -- no WiFi handles, no SD handles,
// no globals. On the device a collector fills it once per frame; in the
// simulator main_sim.cpp fills it with invented numbers. That is the whole
// reason the UI can be developed on a PC: the seam is a plain struct.
#pragma once
#include <stdint.h>
#include "ap_info.h"
#include "signatures.h"

namespace ui {

// Which radio saw it. The dial and the tiles share these colours, so the
// tiles double as the dial's legend and no separate key is needed.
enum Band : uint8_t { BAND_24 = 0, BAND_5 = 1, BAND_BLE = 2 };

struct Contact {
    uint16_t angle;  // 0..359, bearing on the dial
    uint8_t  dist;   // 0..100, from RSSI: 0 is on top of us
    uint8_t  band;   // Band
    uint8_t  age;    // 0 fresh .. 255 stale; drives the fade
};

constexpr int CH24 = 13;          // 2.4GHz channels 1..13
constexpr int CH5  = 8;           // the 5GHz subset we hop
constexpr int MAX_CONTACTS = 48;

// The channels, named rather than computed. 5GHz numbering is not a stride:
// UNII-1 is 36-48 and UNII-3 is 149-161, and the 52-64 block between them is
// DFS -- radar-detection channels we stay off deliberately.
inline constexpr uint8_t CHAN24[CH24] = {1,2,3,4,5,6,7,8,9,10,11,12,13};
inline constexpr uint8_t CHAN5 [CH5]  = {36,40,44,48,149,153,157,161};

// Fixed-size sight rows preserve the full printable Wi-Fi SSID. Legacy
// auxiliary labels retain their smaller storage; native lists wrap at draw time.
constexpr int SSID_MAX   = 20;
constexpr int AP_SSID_MAX = 33; // full 32-byte Wi-Fi SSID plus terminator
constexpr int MAX_SIGHTS = 8;     // rows the codex can show at once

struct Sighting {
    char    ssid[AP_SSID_MAX];    // "" for a hidden network
    uint8_t mac[6];
    int8_t  rssi;
    uint8_t band;
    uint8_t chan;
};

// How the dial searches the field. A sweep finds by bearing, a pulse by
// distance, and a candle not at all -- these are different instruments, not
// different decorations, so the id travels with the setting.
enum Sweep : uint8_t { SW_RADAR = 0, SW_GAZE, SW_PULSE, SW_STAR, SW_CANDLE,
                       // Cosmic sweeps -- drawn from pal:: colours, so they
                       // recolour per theme; offered by every theme but the
                       // gaze's eye requirement.
                       SW_GALAXY, SW_ORBIT, SW_STARFALL, SW_PULSAR, SW_COMET,
                       SW_AURORA, SW_COUNT };

// The adjustable things. Each of these is a knob we found a real reason for
// while building: the backlight because the panel is bright in the dark, and
// the other three because they are the capture trade-offs that were measured
// rather than guessed.
//
// Every field here must carry a default member initializer. The host test in
// sim/test_settings.cpp infers padding from the bytes the constructor leaves
// untouched, so a field without an initializer reads as padding and escapes
// the comparator check.
struct Settings {
    // Minimum confidence an alert must carry to interrupt. This is the knob
    // that makes signature matching usable: most evidence is weak, and an
    // alert that fires on every passing phone is an alert you learn to
    // ignore. CONF_OFF silences them entirely.
    uint8_t  alertMin = 1;    // Conf: 0 LOW, 1 MED, 2 HIGH, 3 OFF
    uint8_t  bright  = 80;    // 1..100 %
    uint16_t dwellMs = 220;   // 100..600, per channel
    uint8_t  bleDuty = 30;    // 0..100 % of the radio BLE may take
    uint8_t  bands   = 0;     // 0 both, 1 = 2.4 only, 2 = 5 only
    uint8_t  idleIdx = 2;     // index into IDLE_S; 0 = never dim
    // Appearance. Not a capture trade-off like the rest of this struct, but
    // it is stored the same way and clamped by the same function.
    uint8_t  theme   = 0;     // pal::ThemeId
    uint8_t  sweep   = 0;     // Sweep
    // Label mode: 0 = on-brand names (UMBRAVOX, CODEX, OMENS, GRIMOIRE...),
    // 1 = plain names (SCAN, FOUND, ALERTS, MENU...). A newcomer switches to
    // plain from the menu so every screen says what it does. It also fills the
    // byte the compiler would otherwise leave as slack, so Settings has NO
    // padding -- which is what lets the host test treat "a byte the constructor
    // never writes" as unambiguously a field someone forgot to initialise.
    //
    uint8_t  labels = 0;      // 0 on-brand, 1 plain
    // Which alert animation plays. Read only by COSMIC MUFFIN, whose four
    // alerts are its own; the other themes keep their single rite.
    uint8_t  alertStyle = 0;  // AlertStyle
    // What the screen does when the idle timeout fires: IdleMode below. Only
    // meaningful while idleIdx != 0. This took the old slack byte: dwellMs
    // makes Settings 2-aligned, so without a byte here the struct would end in
    // padding -- and padding is what the host test must be able to treat as
    // "a field someone forgot to initialise". (autoLog then widened it
    // deliberately; see `spare` below.)
    uint8_t  idleMode = 0;    // IdleMode
    // Start a logging session by itself once the GPS has held a fresh fix for
    // a few seconds (device/autolog.h). OFF by default, so nothing changes
    // for anyone who does not turn it on. Settings page 2.
    uint8_t  autoLog = 0;     // 0 OFF, 1 ON
    // Which way up the panel is driven: ORIENT_LANDSCAPE (the default, and
    // what every older store reads as) or ORIENT_PORTRAIT, the tall 120x160
    // canvas (ui/portrait_layout.h). ATTUNE page 2. This took the reserved
    // byte autoLog left (it used to be `spare`). The BLE bridge setting later
    // widened Settings to 18 bytes including the remembered app; NVS stores named fields, not this layout.
    // clampSettings pulls unknown
    // values -- and PORTRAIT on a board that cannot show it -- to LANDSCAPE.
    uint8_t  orient = 0;      // Orientation
    uint16_t pcapEnabled = 0; // session-only, never restored at boot
    uint16_t activeDiscovery = 0; // opt-in Wi-Fi probe / BLE scan requests
    uint16_t nodeDwellMs = 220; // separate from the handheld dwell
    uint16_t meshProfile = 0;   // 0 Tracking (existing policy), 1 Discovery
    uint16_t bridgeApp = 1;   // remembered app: 1 WarDriveGo, 2 Biscuit, 3 Rune
    uint16_t bleBridge = 0;   // 0 OFF, 1 WarDriveGo, 2 Biscuit, 3 Rune; fills aligned extension
    // Alert beep volume on a board with a speaker (Waveshare 3.5"): 0 OFF, 1 QUIET, 2 NORMAL, 3 LOUD. ATTUNE > recording > ALERT SOUND.
    uint16_t sound = 2;
    // How long the same device stays quiet after it alerted (ui/alert_repeat.h): 0 1 MIN, 1 10 MIN, 2 1 HOUR,
    // 3 UNTIL REBOOT. Trackers travelling with you and drones keep their own clocks. ATTUNE > ALERTS > ALERT REPEAT.
    uint16_t alertRepeat = 1;
};

// Settings.orient. Unknown values clamp to LANDSCAPE.
enum Orientation : uint8_t { ORIENT_LANDSCAPE = 0, ORIENT_PORTRAIT = 1, ORIENT_N = 2 };

// COSMIC MUFFIN's alert animations, chosen by Settings.alertStyle.
enum AlertStyle : uint8_t { AL_SUPERNOVA = 0, AL_VORTEX, AL_COMET, AL_LOCKON,
                            ALERT_STYLE_COUNT };

// Seconds of no touch before the backlight drops. 0 means never.
// What happens at the idle timeout. DIM is the original behaviour and the
// default; unknown stored values clamp to it.
enum IdleMode : uint8_t { IDLE_DIM = 0, IDLE_OFF = 1, IDLE_ANIM = 2, IDLE_MODE_N = 3 };

inline constexpr uint16_t IDLE_S[] = {0, 15, 30, 60, 120, 300};
constexpr int IDLE_N = (int)(sizeof(IDLE_S) / sizeof(IDLE_S[0]));

// The IDLE row's -/+ walk one round-robin list: NEVER, then every timeout
// with DIM, then with OFF, then with ANIM, and round to NEVER again. Stored
// as (idleIdx, idleMode); this maps between the two. Position 0 is NEVER
// whatever mode is stored; 1..15 = 1 + mode * 5 + (idleIdx - 1).
constexpr int IDLE_COMBINED_N = 1 + (IDLE_N - 1) * IDLE_MODE_N;   // 16

// Unknown values read the way clampSettings would clamp them (mode -> DIM,
// idleIdx out of range -> 2).
inline int idleCombinedIndex(uint8_t idleIdx, uint8_t idleMode) {
    if (idleIdx >= IDLE_N) idleIdx = 2;
    if (idleIdx == 0) return 0;
    if (idleMode >= IDLE_MODE_N) idleMode = IDLE_DIM;
    return 1 + idleMode * (IDLE_N - 1) + (idleIdx - 1);
}

// Step the row. Reaching NEVER leaves the stored mode alone; leaving NEVER
// always starts from 15S DIM (+) or 5M ANIM (-).
inline void idleStep(Settings& s, int dir) {
    const int c = (idleCombinedIndex(s.idleIdx, s.idleMode) + (dir < 0 ? IDLE_COMBINED_N - 1 : 1))
                  % IDLE_COMBINED_N;
    if (c == 0) {
        s.idleIdx = 0;
        if (s.idleMode >= IDLE_MODE_N) s.idleMode = IDLE_DIM;
        return;
    }
    s.idleIdx  = (uint8_t)((c - 1) % (IDLE_N - 1) + 1);
    s.idleMode = (uint8_t)((c - 1) / (IDLE_N - 1));
}

constexpr int SET_IDLE_ROW = 5;   // the IDLE row: timeout and mode, round-robin on -/+
constexpr int SET_ROWS = 7;   // six knobs and a reset
// The settings screen has two pages of six knob rows each. The last row
// (RESET, with the PAGE n/2 pager beside CLEAR) is the same on both, so the
// pager never moves under the finger. Page 1 is the original six; page 2
// holds AUTO LOG in its first row and has five rows free for what comes next.
constexpr int SET_PAGES = 2;
constexpr int SET_AUTOLOG_ROW = 0;   // on page 2 (setPage == 1)
constexpr int SET_ORIENT_ROW  = 2;   // on page 2: LANDSCAPE <-> PORTRAIT, round robin on -/+

// How many RSSI samples a device keeps. One per sighting rather than one
// per second: beacons arrive when the hop comes round, so a time-based
// series would be mostly gaps.
constexpr int HIST_N = 28;

// Everything known about one device, for the detail screen.
struct Detail {
    ApInfo info;
    uint32_t observations=0;
    uint8_t nameEvidence=0; // 1 AP-origin name, 2 accepted association exchange (formerly hidden)
    bool     valid = false;
    bool     located = false;
    int32_t  lat7 = 0, lon7 = 0;
    int8_t   bestRssi = 0;
    char     ssid[AP_SSID_MAX] = {0};
    uint8_t  mac[6] = {0};
    int8_t   rssi = 0;
    uint8_t  band = 0, chan = 0;
    uint8_t  threat = 0, conf = 0;
    uint16_t auth = 0;        // ui::AuthBits
    char     why[20] = {0};
    uint32_t firstAgoS = 0, lastAgoS = 0;
    int8_t   hist[HIST_N] = {0};
    uint8_t  histN = 0;      // samples written, capped at HIST_N
};

// One row of the mesh screen. The UI never sees a meshcore::NodeRec --
// device types stop at the State boundary, same as everywhere else.
constexpr int MAX_NODE_ROWS = 16;
struct LocalDiagnostics {
    bool valid=false,active=false,connected=false,streaming=false;
    uint16_t dwellMs=0,bridgeQueued=0;
    uint8_t bridgeMode=0;
    uint32_t started=0,completed=0,failed=0,omitted=0,rxDrops=0,txRetries=0;
    bool operator==(const LocalDiagnostics& b) const {
        return valid==b.valid && active==b.active && connected==b.connected && streaming==b.streaming && dwellMs==b.dwellMs
            && bridgeQueued==b.bridgeQueued && bridgeMode==b.bridgeMode && started==b.started && completed==b.completed
            && failed==b.failed && omitted==b.omitted && rxDrops==b.rxDrops && txRetries==b.txRetries;
    }
};
struct NodeDiagnostics {
    bool known=false,active=false,camp=false;
    bool hasReport=false; uint32_t reportAgeS=0;
    uint8_t assignedCount=0, assignedChannels[10]{};
    uint8_t profile=0;
    uint16_t dwellMs=0,depth=0,capacity=0,peak=0;
    uint32_t ageS=0,drops=0,sendFailed=0,reportRejected=0,scanFailed=0;
    bool operator==(const NodeDiagnostics& b) const {
        for(int i=0;i<10;i++)if(assignedChannels[i]!=b.assignedChannels[i])return false;
        return hasReport==b.hasReport && reportAgeS==b.reportAgeS && assignedCount==b.assignedCount
            && known==b.known && active==b.active && camp==b.camp && profile==b.profile && dwellMs==b.dwellMs
            && depth==b.depth && capacity==b.capacity && peak==b.peak && ageS==b.ageS && drops==b.drops
            && sendFailed==b.sendFailed && reportRejected==b.reportRejected && scanFailed==b.scanFailed;
    }
};
// Local observed Wi-Fi station relationships; not an AP's live association table.
constexpr int CLIENT_ROWS=2;
struct ClientRow {
    uint8_t mac[6]{}; int8_t rssi=0; bool hasRssi=false;
    uint8_t evidence=0,channel=0; uint32_t ageS=0,frames=0;
};
struct ClientList {
    bool available=false; uint16_t total=0,offset=0; uint8_t count=0;
    uint32_t drops=0,evictions=0; ClientRow rows[CLIENT_ROWS]{};
};
struct NodeRow {
    NodeDiagnostics diag;
    bool     live = false;
    uint8_t  id[3] = {0};     // last three octets, which is how nodes are named
    uint8_t  nChan = 0;
    uint8_t  chan0 = 0;
    bool     camp = false;
    uint32_t recs = 0;        // sightings relayed
    uint16_t found = 0;       // devices this one discovered first
    uint8_t  lossPct = 0;     // reports that never arrived
    uint32_t ageS = 0;        // since last heard from
};

// A point on the territory map, already reduced to canvas offsets from the
// centre. The trig lives on the device side so the screen stays arithmetic.
constexpr int MAX_PLOT  = 64;
constexpr int MAX_TRACK = 24;
struct Plot {
    int16_t dx, dy;       // pixels from centre; +y is south
    uint8_t band;
    uint8_t threat;
};

// One remembered alert. Position is kept because "a Flock camera fired at
// 19:42" is much less useful than knowing where you were when it did.
constexpr int MAX_OMEN_ROWS = 6;
struct Omen {
    uint8_t  threat = 0, conf = 0;
    char     name[SSID_MAX] = {0};
    uint32_t epoch = 0;        // UTC, 0 if there was no fix
    uint32_t agoS = 0;
    bool     located = false;
    bool test = false;
    uint32_t id=0;
    uint8_t mac[6]{};
    AlertAddress address=AlertAddress::Missing;
    char why[32]{};
};

// A probe request: a client asking after a network by name. Directed probes
// are a record of where a device has previously connected, which is a
// different kind of finding from "an access point is here".
constexpr int MAX_ECHO_ROWS = 6;
struct Echo {
    char    ssid[AP_SSID_MAX] = {0};
    uint8_t mac[6] = {0};
    int8_t  rssi = 0;
    uint8_t chan = 0;
    uint32_t agoS = 0;
    bool    randomised = false;   // locally-administered, not proof of randomization
    uint32_t observations=0;
    bool wildcard=false,linked=false;uint8_t ap[6]{};
};

// FILES: the owner's session logs on the SD card (/WD-*.csv, the serial
// SDDEL's own policy: device/sdcmd.h). The device keeps the newest
// MAX_FILE_ROWS of them in a FileList (device/filescan.h builds it, newest
// first) and publishes only the FILE_VIS rows on screen into State, the way
// the codex publishes its window of sightings: State is copied by every
// screen's dirty tracking, so a whole list in it would cost RAM ten times.
constexpr int FILE_NAME_MAX = 64;   // relative capture path + NUL
constexpr int MAX_FILE_ROWS = 64;
constexpr int FILE_VIS      = 5;    // rows on screen at once
struct FileRow {
    char     name[FILE_NAME_MAX] = {0};   // relative capture path, as on the card
    uint32_t size = 0;                    // bytes
    bool active = false;
};
struct FileList {
    FileRow  rows[MAX_FILE_ROWS];
    uint8_t  n = 0;            // rows kept, newest first
    uint16_t found = 0;        // logs seen on the card (may exceed n; saturates)
    bool     card = false;     // the card answered the walk
    bool     partial = false;  // the walk stopped at its entry/time bound
    // Only cheap, truthful numbers: the card's capacity (its CSD register,
    // read at mount) and the sum of the logs' sizes from the walk. There is
    // no free space: FatFs's free count can scan the whole FAT (8.4 s
    // measured on a 28.9 GB card).
    uint32_t cardMB = 0;       // 0 = unknown
    uint32_t logKB = 0;        // every log found, KiB rounded up per file; saturates
};

struct State {
    // counters
    uint16_t nets24 = 0, nets5 = 0, ble = 0;
    // the Wi-Fi network found last (capture.cpp fill); findSeq: how many have been found, 0 none yet
    char     findName[33] = {0};
    uint8_t  findChan = 0; int8_t findRssi = 0; uint32_t findSeq = 0;

    // sweep / capture
    uint8_t  chan = 1;            // channel number as labelled, not an index
    bool     on5 = false;         // currently parked in the 5GHz band
    uint8_t  load24[CH24] = {0};  // 0..100 activity per channel
    uint8_t  load5[CH5]  = {0};

    // fix
    bool     gpsFix = false;
    uint8_t  sats = 0;

    // storage
    bool     sdOk = false;
    bool     sdWriteError = false; // latched capture/export failure until reboot
    char     logName[64] = {0};   // absolute recording path
    uint8_t  logState = 0;        // 0 idle, 1 active, 2 no-card
    bool     discoveryPaused = false; // DISCOVERY TX is saved ON but held off while recording

    // chrome
    uint32_t uptimeS = 0;

    Contact  contacts[MAX_CONTACTS];
    uint8_t  nContacts = 0;

    // codex
    uint16_t plotRadius = 42; // coordinate radius used for plots and track
    Sighting sights[MAX_SIGHTS];
    uint8_t  nSights = 0;
    uint16_t totalSights = 0;     // everything known, for the scrollbar
    char pcapStatus[24] = "OFF";
    uint32_t pcapDrops=0;
    LocalDiagnostics localDiag;
    uint8_t meshPage = 0;
    uint8_t detailPage = 0;
    int16_t  scroll = 0;          // first row shown
    uint8_t  screen = 0;          // which screen is up; see nav.h
    uint8_t  filter = 0;          // which band the codex is showing
    uint8_t  setPage = 0;         // settings screen page, 0-based (SET_PAGES)
    Settings set;
    Detail   detail;
    ClientList clients;

    // omens: the alert record
    Omen     omens[MAX_OMEN_ROWS];
    uint8_t  nOmens = 0;
    uint16_t omenTotal = 0;
    int16_t  omenScroll = 0;

    // echoes: probe requests
    Echo     echoes[MAX_ECHO_ROWS];
    uint8_t  nEchoes = 0;
    uint32_t echoDrops=0,echoEvicted=0;bool echoAvailable=true;
    uint16_t echoTotal = 0;
    uint16_t echoClients = 0;

    // territory
    Plot     plots[MAX_PLOT];
    uint8_t  nPlots = 0;
    Plot     track[MAX_TRACK];
    uint8_t  nTrack = 0;
    uint16_t plotTotal = 0;    // located APs that exist
    uint16_t plotBeyond = 0;   // ...of which fall outside the range
    uint16_t rangeM = 250;

    // mesh
    NodeRow  nodes[MAX_NODE_ROWS];
    uint8_t  nNodes = 0;
    bool     coreCamping = false;
    uint8_t  coreChan = 0;
    uint32_t coreFrames = 0;   // this radio only
    uint32_t meshHits = 0;     // every sighting, local and relayed
    uint8_t  meshLossPct = 0;  // reports lost, across every live node
    uint8_t  meshCoords = 0;   // live coordinators (0 = the Core runs the nodes itself)
    uint16_t meshCoordNodes = 0;  // nodes the live coordinators carry (the handheld cannot list them: the batches name none)
    // Mesh network id (device/mesh.h): 0 = the open network, else a private one.
    // enrollSecs counts down a pairing window opened from the MESH screen.
    uint8_t  netId = 0;
    uint8_t  enrollSecs = 0;
    uint16_t coreFound = 0;    // devices this radio discovered first

    // The live alert, if any. `alertAtMs` is when it was last seen; the
    // screen fades it out rather than latching, so a card on the glass means
    // the thing is still in range.
    uint8_t  alertThreat = 0;
    uint8_t  alertConf = 0;
    char     alertWhy[20] = {0};
    char     alertName[SSID_MAX] = {0};
    bool     alertActive = false;
    uint16_t alertAge = 0;        // ms since this alert first appeared

    // Where the finger is, in canvas coordinates. -1 when up.
    int16_t  touchX = -1, touchY = -1;
    bool     touchDown = false;

    uint32_t frame = 0;           // animation clock; drives the sweep

    // FILES (ui/files.h): the visible window of the log list, and the
    // screen's interaction state. All defaulted, so a State built anywhere
    // else (the wasm bridge, the designer preview) shows nothing of it.
    FileRow  fileRows[FILE_VIS];
    uint8_t  nFileRows = 0;       // rows in the window
    uint8_t  fileTotal = 0;       // rows in the list
    uint16_t fileFound = 0;       // logs on the card (fileTotal is capped)
    int16_t  fileScroll = 0;      // list index of fileRows[0]
    int8_t   fileSel = -1;        // list index selected, -1 none
    int8_t   fileActive = -1;     // list index of the logging session, -1 none
    char     fileSelName[FILE_NAME_MAX] = {0};
    uint32_t fileSelSize = 0;
    bool     fileConfirm = false; // the delete confirmation is up
    uint8_t  fileResult = 0;      // 0 none, 1 DELETED, 2 FAILED (shown ~2 s)
    bool     fileCard = false;
    bool     filePartial = false;
    uint32_t cardMB = 0;          // card capacity, 0 unknown
    uint32_t fileLogKB = 0;       // total of the logs found

    // Theme pack folders on the SD card that were skipped at boot (bad file,
    // clash, over the limit, or a reset while loading one). ASPECT shows the
    // count so a failure is visible without a computer; the reasons are in
    // /diag.log. Saturates at 255.
    uint8_t  packsSkipped = 0;
};

// Nodes reporting to this mesh, for the status strips: the ones this handheld lists plus the ones its coordinators carry.
inline int nodesLive(const State& s) { return (int)s.nNodes + (int)s.meshCoordNodes; }

} // namespace ui
