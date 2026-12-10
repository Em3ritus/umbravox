// Designer 2.0, 2.0 alerts layer 2: where an alert block's five lines start when the designer turns "place the words" on. Pure (no
// DOM, no rule of the format): the loader still judges the result (inside the block, no overlap, each at least its minimum).
import { ALERT_LINES } from './bridge.js';

// rect: the block's own JSON rect [x, y, w, h] (the frame its lines are written in); min(line) -> {w, h} (bridge lineMin, the
// loader's minimum in the 5x7) or null. Returns {eye, name, why, conf, device: {rect}}: stacked down the middle of the block, the
// eye a square on top, the text lines the block's width less 4 px a side, centred down when they fit with some room.
export function defaultWords(rect, min) {
  const [x, y, w, h] = rect;
  const m = Object.fromEntries(ALERT_LINES.map((l) => [l, min(l) || { w: 8, h: 8 }]));
  const order = ['eye', 'name', 'why', 'conf', 'device'];
  let gap = 4;
  let H = { eye: Math.max(m.eye.h, 24), name: Math.max(m.name.h, 20), why: Math.max(m.why.h, 12), conf: Math.max(m.conf.h, 18), device: Math.max(m.device.h, 12) };
  const total = () => order.reduce((t, l) => t + H[l], 0) + gap * (order.length - 1);
  if (total() > h - 2 * gap) { gap = 1; H = Object.fromEntries(order.map((l) => [l, m[l].h])); }   // a small block: each at its minimum
  const tw = Math.max(1, w - 8);
  let cy = y + Math.max(0, Math.floor((h - total()) / 2));
  const out = {};
  for (const l of order) {
    const lw = l === 'eye' ? Math.max(m.eye.w, H.eye) : tw;
    out[l] = { rect: [x + Math.floor((w - lw) / 2), cy, lw, H[l]] };
    cy += H[l] + gap;
  }
  return out;
}
