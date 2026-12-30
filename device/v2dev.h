// v2dev.h -- UMBRAVOX 2.0 on the device (ws-c5-35-v2 only; docs/v2/format.md).
//
// boot() loads the built-in format-2 theme from flash and, when /themes/v2.txt
// names one, a theme from the SD card (under a boot-loop guard). tick() runs once
// per loop after touch dispatch: its first call shows the active theme's start
// screen; after that it follows the router's screen and runs the way out (a still
// 3 s hold anywhere opens the built-in theme's menu).
#pragma once
#if defined(UMBRAVOX_V2)
#include <stdint.h>
#include "../ui/nav.h"
namespace ui { struct State; }
class Arduino_GFX;

namespace v2dev {

void boot();                           // after themeload::scan(); never fails (worst case: no runner, today's UI)
int  skipped();                        // 0 or 1: a named SD theme was refused (added to s.packsSkipped)
bool rebootWanted();                   // THEMES > USE wrote /themes/v2.txt: the caller restarts (as the console REBOOT)
bool tick(ui::Nav& nav, uint32_t now); // true when it changed nav.screen (the caller then enters it)
int  listRows();                       // the runner's list's visible rows on a screen it draws (Codex, Echoes, Omens, Files, Domain), else 0
int  mapRadius();                      // the map block's radius on a screen it draws (Domain; 65 for the built-in), else 0
bool haloIdle();                       // the active theme has living parts (em3 blocks): the idle animation is its halo
void idleHalo(Arduino_GFX* gfx, uint32_t now, bool enter);   // once per loop pass while idle: a few rows of the frame each time
void meshDemo(int n);                  // console MESHDEMO n: n fake mesh nodes from the next fill (0: none; bench only)
void fillMeshDemo(ui::State& s);       // after meshcore::fill: add them

}  // namespace v2dev
#endif
