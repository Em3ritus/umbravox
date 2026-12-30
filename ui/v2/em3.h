// em3.h -- the EM3RITUS theme's living parts ("em3" blocks): the daemon on Scan, the seal frame and its halo menu on every
// screen, the nodes wired to the sigil, the halo as Detail's signal gauge and Domain's compass, the sigil alert, the idle halo.
//
// Everything drawn comes from a Look: small whole numbers worked out once per tick from the live data. changed() turns two
// Looks into the rects whose pixels differ, so repainting only those gives exactly the full picture (sim/test_em3.cpp).
// The daemon is one 8-bit picture whose value says which part a pixel belongs to (tools/gen-em3ritus.py); a frame's 256
// colours are built from the Look and drawing is one lookup per pixel. Whole-number maths only: the C5 has no FPU.
#pragma once
#include "../scan_render.h"
#include "../mesh_render.h"
#include "nav.h"

namespace v2em3 {

enum Part : uint8_t { PT_SCAN, PT_FRAME, PT_WEB, PT_GAUGE, PT_COMPASS, PT_N };
inline constexpr const char* kParts[PT_N] = {"scan", "frame", "web", "gauge", "compass"};
constexpr int NODES = 12, ITEMS = 8;
constexpr uint32_t TICK_MS = 66;
constexpr uint32_t INTRO_MS = 2600, OPEN_MS = 400, POP_MS = 55, HINT_MS = 12000;
constexpr int MAX_RECTS = 9;
constexpr int CARD_W = 200, CARD_H = 70;                           // the smallest LOW or MED card

uieng::Rect partRect(Part p);                                      // where part p sits: fixed, its art is drawn for that place
// The nodes, normalised from the Scan scene's or the Nodes scene's list.
struct NodeRow { uint8_t id[3]; bool live; uint32_t ageS; };
// Which node owns which mark, for good (the device keeps it across restarts).
struct Slots { uint8_t id[NODES][3]; uint16_t used; };

// What Scan shows (words are ready to draw).
struct Look {
    // the daemon
    uint8_t nodes = 0, act = 0, rot = 0, light = 0, smoke = 0, wave = 0, sigil = 0, tip = 0, pulse = 0, hue = 0, intro = 0;
    uint8_t win[NODES] = {};      // 0 dark, 1 lit, 2..7 flaring, +8 joining (gold)
    uint8_t spark[NODES] = {};    // 0 none, 1..12 along the way to the sigil
    // the readings
    char cnt[3][8] = {}, chan[12] = {}, rate[12] = {}, sats[8] = {}, find[34] = {};
    uint8_t hot[3] = {}, findInk = 0;
    // the menu over any screen: open 0..5 (5 = full), pop 0..8 symbols, pick the symbol touched (-1 none)
    uint8_t open = 0, pop = 0; int8_t pick = -1;
    // the Nodes screen
    uint8_t node[NODES] = {};     // 0 none, 1 dark, 2 lit, +4 chosen
    uint8_t run[NODES] = {};      // a report's light on the wire: 0 none, 1..10
    char foot[5][24] = {};        // name, heard, channels, finds, link
    uint8_t gauge = 0;            // Detail: 0..16 of the half ring lit
};

struct State {
    Slots slots{}; bool slotsChanged = false;
    bool started = false, live[NODES] = {}, seen[NODES] = {};
    uint32_t ageS[NODES] = {}, reportAt[NODES] = {}, joinAt[NODES] = {};
    bool reported[NODES] = {}, joining[NODES] = {};
    uint32_t firstAt = 0, lastTick = 0, rotAcc = 0, smokeAcc = 0, actAcc = 0;
    long cnt[3] = {-1, -1, -1}, hist[13] = {}; uint32_t hotAt[3] = {}, waveAt = 0, histAt = 0, findSeq = 0; bool hot[3] = {}, wave = false; int nHist = 0;
    uint32_t menuAt = 0; bool menu = false; int8_t pick = -1;
    int chosen = -1;
    char joined[24] = {}; uint32_t joinedAt = 0; bool joinedOn = false;
    Look look;                    // as last handed out for drawing
};

void useRam(void* (*alloc)(size_t));                               // once, before drawing: the big pictures into faster memory (kept; no memory: drawn from flash)
int  slotFor(State& s, const uint8_t id[3], bool live);           // -1: twelve living nodes already hold the marks
void stepScan(State& s, const scanr::ScanScene& sc, uint32_t now);  // once per tick; writes s.look
void stepMesh(State& s, const mshr::MeshScene& m, uint32_t now);
void stepFrame(State& s, uint32_t now);                            // any screen: the sigil's pulse and the menu
void setGauge(State& s, int rssi);

void drawSigil(scanr::S& s, int cx, int cy, int level);             // an Omens row: 0 low, 1 medium, 2 high (burning), 3 a test

// The halo menu.
void openMenu(State& s, uint32_t now);
void closeMenu(State& s);
int  itemAt(int x, int y);                                         // the symbol under a finger, -1 none
void touchMenu(State& s, int item);                                // the symbol to light (-1 none)
v2theme::ScreenKind itemScreen(int item);                          // v2nav::kWheel
uieng::Rect itemRect(int item);
uieng::Rect sigilRect(bool scan);                                  // where a touch opens the menu
uieng::Rect nodeRect(int k);                                       // the Nodes screen: node k's touch area

// The rects of part `p` whose pixels differ between two Looks; MENU is asked for apart (it covers everything).
int  changed(Part p, const Look& a, const Look& b, uieng::Rect* out, int cap);
int  changedMenu(const Look& a, const Look& b, uieng::Rect* out, int cap);
void draw(scanr::S& s, Part p, const Look& k, uint8_t screenKind);
void drawMenu(scanr::S& s, const Look& k);

// The alert ("rite": "sigil"): the halo comes forward, the sigil draws itself in green, flashes and burns gold.
void drawAlert(scanr::S& s, const uieng::Rect& r, const scanr::AlertScene& a);
int  movedAlert(const uieng::Rect& r, const scanr::AlertScene& a, int was, uieng::Rect* out, int cap);
int  settledAt();

// The idle screen: the halo alone, slowly turning, a light running round it.
void drawIdle(scanr::S& s, uint32_t ms);

}  // namespace v2em3
