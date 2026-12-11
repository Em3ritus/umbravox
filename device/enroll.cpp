// Node enrolment (see enroll.h). Moved out of main.cpp unchanged in behaviour.
#include <Arduino.h>
#include <esp_now.h>
#include "enroll.h"
#include "enrollwin.h"
#include "radio_policy.h"
#include "meshcore.h"
#include "meshlive.h"
#include "mesh.h"
#include "prefs.h"
#include "elog.h"

// --- enrolment: pairing a node/coordinator onto this CYD's private network ---
// ENROLL (from the UI or the console) mints a random private network id if this
// CYD is still open (id 0), saves it, and broadcasts an invite for 60s. An OPEN
// node/coordinator in range adopts the id and locks to it; already-enrolled gear
// ignores the invite, so a neighbour cannot steal a node that is already yours.
namespace enroll {
namespace {
const uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
enrollwin::State win;                // when to transmit, and for how long (enrollwin.h)
uint8_t  oldNet = 0;                 // the net we are telling our nodes to leave

// Any board still answering on this net: nodes heard in the last 20 s, or
// live coordinators. A reset stays up for as long as this is true. 20 s is the
// old node-table timeout: the table now keeps a silent node 75 s (meshlive.h),
// which would hold every reset up to 55 s longer for nothing.
LiveBoardsFn liveBoards = nullptr;   // e.g. the coordinator collector (set by main.cpp)
bool boardsHeard() {
    return meshcore::heardWithin(millis(), meshlive::BOARD_QUIET_MS) > 0
        || (liveBoards && liveBoards());
}
} // namespace

void setLiveBoardsHook(LiveBoardsFn fn) { liveBoards = fn; }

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
