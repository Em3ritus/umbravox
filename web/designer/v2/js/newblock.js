// Designer 2.0 stage (c1): what a new block starts as, and where it goes. No DOM, no rule of the format: the editor
// tries each candidate and the device loader says whether it fits (editor.js addBlock / canAdd).
import { SUGGEST } from './props.js';

// The smallest keys per type that the loader takes, with the size (w, h) the block starts at. The rect's place is freeSpot's.
export const NEW_BLOCK = {
  text: { w: 100, h: 50, text: 'X' }, value: { w: 100, h: 50, source: 'mesh.nodes' },
  picture: { w: 60, h: 50, art: 'a.art' }, button: { w: 100, h: 50, on_tap: 'back' }, group: { w: 100, h: 50 },
  count: { w: 100, h: 60, source: 'wifi.count' }, badge: { w: 62, h: 62 }, channel: { w: 100, h: 44 },
  radar: { w: 100, h: 100 }, spectrum: { w: 100, h: 44 },
  list: { w: 300, h: 200, source: 'codex.filtered', row_h: 44 }, para: { w: 300, h: 100, source: 'omens.detail', line_h: 12, lines: 8 },
  map: { w: 224, h: 168 }, chart: { w: 300, h: 40 }, touchpad: { w: 304, h: 128 },
  // GRIMOIRE: the seal, a square centred where the built-in radar sits (`at` is where it goes, not a free spot; the loader refuses a seal
  // elsewhere). 188 rates GREEN on the speed meter (190 is the last that does) on the built-in scan screen with its radar taken out (a live seal
  // repaints its whole square: 192 to 202 are AMBER, 204 and up RED); a seal on top of the radar is RED at any side.
  seal: { w: 188, h: 188, at: [198, 66] },
  // EM3RITUS: the seal frame with the sigil button; every part has one place, so `at` is where it goes.
  em3: { w: 480, h: 320, at: [0, 0], part: 'frame' },
  // 2.0 alerts: the hero card (where the built-in alert draws), shown at any alert level. `at` is where it goes (not a free spot).
  alert: { w: 340, h: 216, at: [124, 52], when: 'scan.alert' },
};

export const sourcesFor = (type) => SUGGEST.source[type] || [];

const PANEL_W = 480, PANEL_H = 320, TOP = 48, STEP = 4;

// The first point on the 4 px grid (rows from y = 48 down, left to right) where a w x h rect fits the panel and overlaps
// none of `taken` ({x, y, w, h}); [8, 48] when there is none. `from` [x, y] moves the first point (the body of an engine
// screen starts at 8, 52: the editor tries that second when the loader refuses the first).
// `bounds` [w, h] replaces the panel's size (a list row's cells are placed inside the row).
export function freeSpot(w, h, taken, from = [0, TOP], bounds = [PANEL_W, PANEL_H]) {
  for (let y = from[1]; y + h <= bounds[1]; y += STEP) {
    for (let x = from[0]; x + w <= bounds[0]; x += STEP) {
      if (!taken.some((t) => x < t.x + t.w && t.x < x + w && y < t.y + t.h && t.y < y + h)) return [x, y];
    }
  }
  return [8, 48];
}

// Where a new block of `type` goes in a screen file's top-level `blocks` (items): the loader refuses a block drawn after an alert
// block that overlaps it while both show, so a new block goes BEFORE the first item that is, or holds, an alert block (the
// built-in Scan has a group holding the alert, then a full-screen HIGH alert last). A new alert block, and a screen with no alert,
// append: nothing follows an alert then. The shape is judged by the loader, not here.
export function insertIndex(items, type) {
  if (type === 'alert' || !Array.isArray(items)) return Array.isArray(items) ? items.length : 0;
  const holds = (b) => b && typeof b === 'object' && (b.type === 'alert' || (b.type === 'group' && Array.isArray(b.blocks) && b.blocks.some((c) => c && c.type === 'alert')));
  const i = items.findIndex(holds);
  return i < 0 ? items.length : i;
}
