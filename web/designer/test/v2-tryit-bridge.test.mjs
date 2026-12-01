// Designer 2.0 stage (d), task 2: the try-it driver through the wasm bridge and createV2(M).tryit.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2, files, info;
before(async () => {
  v2 = createV2(await loadModule());
  files = new Map(Object.entries(walk(path.join(ROOT, 'ui/v2/builtin'))).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
  info = v2.load(files);
});

const RANK = { none: 0, moved: 1, device: 2 };
// A tap on a point: down, then up. The stronger of the two answers.
function tap(t, x, y, now) {
  const a = t.step(now, true, x, y), b = t.step(now + 60, false, x, y);
  return RANK[a] >= RANK[b] ? a : b;
}
const idx = (id) => info.screens.findIndex((s) => s.id === id);
const centre = (b) => [b.x + (b.w >> 1), b.y + (b.h >> 1)];
// Restart and tap the points in turn; the answer of the last.
function replay(t, pts) { t.restart(); let r = 'none'; for (const [x, y] of pts) r = tap(t, x, y, 3000); return r; }
// The tap points that lead from the start to screen `id` (each step a block tap that moved; depth first, at most 3 deep).
function pathTo(t, id) {
  for (let d = 0; d <= 3; d++) { const r = search(t, id, [], d); if (r) return r; }
  return null;
}
function search(t, id, pts, depth) {
  replay(t, pts);
  if (t.screen() === idx(id)) return pts;
  if (depth === 0) return null;
  const here = t.screen();
  for (const b of v2.blocks(here).reverse()) {
    const p = centre(b);
    if (replay(t, [...pts, p]) === 'moved' && t.screen() !== here) {
      const r = search(t, id, [...pts, p], depth - 1);
      if (r) return r;
    }
  }
  return null;
}

test('try_parity_menu: a Scan tap that moves lands on the menu screen the loader lists', () => {
  assert.equal(info.ok, true);
  const t = v2.tryit;
  assert.equal(t.begin(0), true);
  assert.equal(t.screen(), info.start);
  const pts = pathTo(t, 'menu');
  assert.ok(pts && pts.length === 1, 'one tap from Scan reaches the menu');
  assert.equal(replay(t, pts), 'moved');
  assert.equal(t.screen(), idx('menu'));
});

test('try_device_note: an Attune settings toggle is a device hit with a note; the screen stays', () => {
  const t = v2.tryit;
  assert.equal(t.begin(0), true);
  const pts = pathTo(t, 'attune');
  assert.ok(pts, 'Attune is reachable');
  replay(t, pts);
  const attune = t.screen();
  let got = null;
  for (const b of v2.blocks(attune).reverse()) {
    replay(t, pts);
    if (tap(t, ...centre(b), 9000) === 'device') { got = b; break; }
  }
  assert.ok(got, 'an Attune block is a device action');
  assert.notEqual(t.note(), '');
  assert.equal(t.screen(), attune);
});

test('try_ends_on_load: a load ends the try: step is none and frame is null until begin', () => {
  const t = v2.tryit;
  assert.equal(t.begin(0), true);
  v2.load(files);
  assert.equal(t.step(100, true, 10, 10), 'none');
  assert.equal(t.frame(), null);
  assert.equal(t.begin(0), true);
  assert.ok(t.frame());
  t.end();
  assert.equal(t.frame(), null);
  assert.equal(t.step(100, true, 10, 10), 'none');
});

test('try_frame_matches_render: right after begin the frame is the start screen render', () => {
  const t = v2.tryit;
  assert.equal(t.begin(0), true);
  const f = t.frame(), r = v2.render(info.start, 0);
  assert.equal(f.length, 480 * 320);
  const px = (i) => { const v = f[i], r5 = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31; return [(r5 << 3) | (r5 >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)]; };
  for (let i = 0; i < f.length; i++) {
    const [R, G, B] = px(i);
    if (R !== r.data[i * 4] || G !== r.data[i * 4 + 1] || B !== r.data[i * 4 + 2]) assert.fail('pixel ' + i + ' differs');
  }
});

test('try_begin_refuses_nothing_drawable_and_back', () => {
  const t = v2.tryit;
  v2.load(new Map());
  assert.equal(t.begin(0), false);
  v2.load(files);
  assert.equal(t.begin(0), true);
  assert.equal(typeof t.canBack(), 'boolean');
  assert.equal(t.ring(), false);
  t.back(); t.restart();
  assert.equal(t.screen(), info.start);
});
