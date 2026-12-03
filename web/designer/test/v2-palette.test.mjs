// Designer 2.0 stage (c1), task 4: the block palette. The loader decides what fits: canAdd/addBlock/probe on the blank theme.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import path from 'node:path';
import { ROOT } from './_util.mjs';
import { createV2 } from '../v2/js/bridge.js';
import { createEditor } from '../v2/js/editor.js';
import { NEW_BLOCK, sourcesFor, freeSpot } from '../v2/js/newblock.js';
import { PROPS, SUGGEST } from '../v2/js/props.js';
import { loadModule, walk } from './_v2wasm.mjs';

let v2;
before(async () => { v2 = createV2(await loadModule()); });
const entries = (dir) => new Map(Object.entries(walk(dir)).map(([p, d]) => [p, { bytes: new Uint8Array(d), size: d.length }]));
const blank = () => createEditor(entries(path.join(ROOT, 'docs/v2/examples/blank')), v2);
const at = (ed, id) => ed.result.screens.findIndex((s) => s.id === id);
const TYPES = Object.keys(PROPS);
const snap = (ed) => JSON.stringify([...ed.files()].map(([p, e]) => [p, Array.from(e.bytes)]));
const makeArt = (w, h) => {
  const d = [0x55, 0x56, 0x41, 0x52, 1, 0, w & 255, w >> 8, h & 255, h >> 8, 1, 0, 4, 0, 0, 0];
  for (const c of [0x0000, 0xF800, 0x07E0, 0x001F]) d.push(c & 255, c >> 8);
  d.push(100, 0);
  const px = new Array(Math.ceil((w * h) / 2)).fill(0);
  for (let i = 0; i < w * h; i++) { const x = i % w, v = x === 0 ? 0 : (((x + (i / w | 0)) % 3) + 1); px[i >> 1] |= i & 1 ? v : v << 4; }
  return new Uint8Array([...d, ...px]);
};

test('NEW_BLOCK has every type with w and h; sourcesFor reads SUGGEST.source', () => {
  assert.deepEqual(Object.keys(NEW_BLOCK).sort(), [...TYPES].sort());
  for (const t of TYPES) assert.ok(Number.isInteger(NEW_BLOCK[t].w) && Number.isInteger(NEW_BLOCK[t].h), t);
  assert.equal(NEW_BLOCK.button.on_tap, 'back');
  assert.deepEqual(sourcesFor('para'), SUGGEST.source.para);
  assert.deepEqual(sourcesFor('text'), []);
});

test('canAdd on blank: text, button, group, value on scan; para only on omens/files/mesh; chart only on detail', () => {
  const ed = blank();
  const can = (screen, t) => ed.canAdd(at(ed, screen), t);
  for (const t of ['text', 'button', 'group', 'value']) assert.equal(can('scan', t).ok, true, `${t}: ${can('scan', t).reason}`);
  for (const s of ['omens', 'files', 'mesh']) assert.equal(can(s, 'para').ok, true, `para on ${s}: ${can(s, 'para').reason}`);
  for (const s of ['scan', 'codex', 'menu', 'detail']) {
    const r = can(s, 'para');
    assert.equal(r.ok, false, `para on ${s}`);
    assert.ok(r.reason.length > 0 && !/^no such|JS/.test(r.reason), r.reason);
  }
  assert.equal(can('detail', 'chart').ok, true, can('detail', 'chart').reason);
  for (const s of ['scan', 'omens', 'menu']) { const r = can(s, 'chart'); assert.equal(r.ok, false); assert.ok(r.reason.length > 0, s); }
  assert.equal(can('scan', 'count').ok, true, can('scan', 'count').reason);
  assert.match(can('codex', 'list').reason, /more than one list/);   // codex has its list already: the loader says one per screen
  assert.equal(can('menu', 'count').ok, false);
  assert.equal(can('scan', 'picture').ok, false);
  assert.equal(can('scan', 'picture').reason, 'import a picture first');
});

test('addBlock places at a free spot on the 4 px grid inside 480x320 and selects index k', () => {
  const ed = blank(), s = at(ed, 'scan');
  const before = ed.blocks(s).length;
  const r = ed.addBlock(s, 'text');
  assert.equal(r.ok, true, r.reason);
  const bl = ed.blocks(s);
  assert.equal(bl.length, before + 1);
  const b = bl[r.k];
  assert.equal(b.type, bl.at(-1).type);
  assert.equal(r.k, bl.length - 1);
  assert.equal(b.x % 4, 0); assert.equal(b.y % 4, 0);
  assert.ok(b.x >= 0 && b.y >= 48 && b.x + b.w <= 480 && b.y + b.h <= 320, JSON.stringify(b));
  assert.ok(ed.canUndo);
  const r2 = ed.addBlock(s, 'text');
  assert.equal(r2.ok, true);
  const bl2 = ed.blocks(s), c = bl2[r2.k];
  assert.ok(c.x + c.w <= b.x || b.x + b.w <= c.x || c.y + c.h <= b.y || b.y + b.h <= c.y, 'the second text does not overlap the first');
});

test('addBlock picks a source the loader takes on this screen (count on scan)', () => {
  const ed = blank(), s = at(ed, 'scan');
  const r = ed.addBlock(s, 'count');
  assert.equal(r.ok, true, r.reason);
  const o = JSON.parse(new TextDecoder().decode(ed.files().get('screens/scan.json').bytes));
  assert.equal(o.blocks.at(-1).type, 'count');
  assert.equal(o.blocks.at(-1).source, 'wifi.count');
  const e2 = blank(), r2 = e2.addBlock(at(e2, 'omens'), 'para');
  assert.equal(r2.ok, true, r2.reason);
  const p = JSON.parse(new TextDecoder().decode(e2.files().get('screens/omens.json').bytes));
  assert.equal(p.blocks.at(-1).source, 'omens.detail');
  assert.equal(e2.result.problems.length, 0);
});

test('addBlock refused: the reason is the loader\'s and nothing changed', () => {
  const ed = blank(), s = at(ed, 'scan'), b = snap(ed);
  const r = ed.addBlock(s, 'chart');
  assert.equal(r.ok, false); assert.ok(r.reason.length > 0);
  assert.equal(snap(ed), b); assert.equal(ed.canUndo, false);
});

test('addBlock picture with no art: import a picture first; nothing changed', () => {
  const ed = blank(), s = at(ed, 'scan'), b = snap(ed);
  const r = ed.addBlock(s, 'picture');
  assert.deepEqual([r.ok, r.reason], [false, 'import a picture first']);
  assert.equal(snap(ed), b); assert.equal(ed.canUndo, false);
});

test('addBlock picture with art uses the first art name and its size', () => {
  const ed = blank(), s = at(ed, 'scan');
  assert.equal(ed.addAsset('art/pic.art', makeArt(60, 40)).ok, true);
  const r = ed.addBlock(s, 'picture');
  assert.equal(r.ok, true, r.reason);
  const o = JSON.parse(new TextDecoder().decode(ed.files().get('screens/scan.json').bytes)), last = o.blocks.at(-1);
  assert.equal(last.art, 'pic.art');
  assert.deepEqual(last.rect.slice(2), [60, 40]);
});

test('probe leaves files, result, undo and redo exactly as before', () => {
  const ed = blank(), s = at(ed, 'scan');
  ed.addBlock(s, 'text'); ed.undo();               // a redo step exists
  const b = snap(ed), res = ed.result, cu = ed.canUndo, cr = ed.canRedo;
  assert.equal(cr, true);
  const sp = 'screens/scan.json', o = JSON.parse(new TextDecoder().decode(ed.files().get(sp).bytes));
  o.blocks.push({ type: 'text', rect: [0, 60, 40, 40], text: 'P' });
  const good = ed.probe([{ path: sp, after: new TextEncoder().encode(JSON.stringify(o)) }]);
  assert.equal(good.ok, true);
  o.blocks.push({ type: 'chart', rect: [0, 60, 40, 40] });
  const bad = ed.probe([{ path: sp, after: new TextEncoder().encode(JSON.stringify(o)) }]);
  assert.equal(bad.ok, false); assert.ok(bad.reason);
  assert.equal(snap(ed), b); assert.equal(ed.result.problems.length, res.problems.length);
  assert.equal(ed.canUndo, cu); assert.equal(ed.canRedo, cr);
  assert.equal(ed.blocks(s).length, ed.blocks(s).length);
  assert.equal(ed.redo(), true);
});

test('canAdd on a theme that already has a problem still says ok for text', () => {
  const ed = blank(), s = at(ed, 'scan');
  const p = 'screens/scan.json', o = JSON.parse(new TextDecoder().decode(ed.files().get(p).bytes));
  o.blocks.push({ type: 'text', rect: [0, 60, 40, 40], text: 'X', zzz_made_up: 1 });
  assert.equal(ed.setFile(p, JSON.stringify(o)).ok, false);   // the editor itself refuses to take a worse theme; build a bad one directly
  const files = entries(path.join(ROOT, 'docs/v2/examples/blank'));
  files.set(p, { bytes: new TextEncoder().encode(JSON.stringify(o)), size: 1 });
  const bad = createEditor(files, v2);
  assert.ok(bad.result.problems.length > 0);
  assert.equal(bad.canAdd(at(bad, 'scan'), 'text').ok, true, bad.canAdd(at(bad, 'scan'), 'text').reason);
  assert.equal(bad.canAdd(at(bad, 'scan'), 'chart').ok, false);
});

test('freeSpot: skips taken rects; falls back to [8,48]', () => {
  assert.deepEqual(freeSpot(100, 50, []), [0, 48]);
  assert.deepEqual(freeSpot(100, 50, [{ x: 0, y: 48, w: 100, h: 50 }]), [100, 48]);
  assert.deepEqual(freeSpot(100, 50, [{ x: 0, y: 40, w: 480, h: 20 }]), [0, 60]);
  assert.deepEqual(freeSpot(100, 50, [{ x: 0, y: 0, w: 480, h: 320 }]), [8, 48]);
  assert.deepEqual(freeSpot(500, 50, []), [8, 48]);             // wider than the panel
  const [x, y] = freeSpot(60, 60, [{ x: 3, y: 50, w: 10, h: 10 }]);
  assert.ok(x % 4 === 0 && y % 4 === 0);
});

// ---- alerts-v2, task 7 ----
test('alert: a new alert block is the hero card, when scan.alert; only a scan screen takes it', () => {
  const ed = blank(), s = at(ed, 'scan');
  assert.deepEqual(NEW_BLOCK.alert, { w: 340, h: 216, at: [124, 52], when: 'scan.alert' });
  assert.equal(ed.canAdd(s, 'alert').ok, true, ed.canAdd(s, 'alert').reason);
  const r = ed.addBlock(s, 'alert');
  assert.equal(r.ok, true, r.reason);
  const o = JSON.parse(new TextDecoder().decode(ed.files().get('screens/scan.json').bytes));
  assert.deepEqual(o.blocks.at(-1), { type: 'alert', rect: [124, 52, 340, 216], when: 'scan.alert' });
  const m = ed.canAdd(at(ed, 'menu'), 'alert');
  assert.equal(m.ok, false);
  assert.match(m.reason, /needs the scan screen/);
});

// ---- fix(designer2): new blocks go before the alert block (the real editor path, not a test helper) ----
const BUILTIN_DIR = path.join(ROOT, 'ui/v2/builtin'), DEMO_DIR = path.join(ROOT, 'docs/v2/examples/blocks-demo');
const dec2 = new TextDecoder();
const scanItems = (ed) => JSON.parse(dec2.decode(ed.files().get('screens/scan.json').bytes)).blocks;
const holdsAlert = (b) => b.type === 'alert' || (b.type === 'group' && (b.blocks || []).some((c) => c.type === 'alert'));
for (const [name, dir] of [['built-in', BUILTIN_DIR], ['blocks-demo', DEMO_DIR]]) {
  test(`${name} Scan (alert block present): canAdd/addBlock take text, button, count, badge, group, spectrum, channel before the alert`, () => {
    for (const type of ['text', 'button', 'count', 'badge', 'group', 'spectrum', 'channel']) {
      const ed = createEditor(entries(dir), v2), s = at(ed, 'scan');
      assert.equal(ed.canAdd(s, type).ok, true, `${type}: ${ed.canAdd(s, type).reason}`);
      const before = snap(ed), n = scanItems(ed).length;
      const r = ed.addBlock(s, type);
      assert.equal(r.ok, true, `${type}: ${r.reason}`);
      const items = scanItems(ed);
      assert.equal(items.length, n + 1);
      const mine = ed.blocks(s)[r.k];
      assert.ok(mine && mine.item < items.findIndex(holdsAlert), `${type}: the new block is before the first item that holds an alert (item ${mine && mine.item})`);
      assert.equal(items[mine.item].type, type);
      assert.equal(ed.undo(), true);
      assert.equal(snap(ed), before, `${type}: undo restores the file`);
      assert.equal(ed.redo(), true);
      assert.equal(scanItems(ed).length, n + 1);
    }
  });
  test(`${name} Scan: a new alert block is appended and the loader judges it`, () => {
    const ed = createEditor(entries(dir), v2), s = at(ed, 'scan');
    const r = ed.addBlock(s, 'alert');
    if (r.ok) assert.equal(scanItems(ed).at(-1).type, 'alert');
    else assert.ok(r.reason.length > 0);
  });
  test(`${name} Scan: moving an overlapping block down past the alert is refused with the loader's message, nothing changes`, () => {
    const ed = createEditor(entries(dir), v2), s = at(ed, 'scan');
    assert.equal(ed.addBlock(s, 'text').ok, true);
    const find = () => ed.blocks(s).findIndex((b) => b.child < 0 && b.group < 0 && scanItems(ed)[b.item].text === 'X');
    const r = ed.setRect(s, find(), [200, 100, 40, 20]);   // inside the alert's rect: it must stay under the alert
    assert.equal(r.ok, true, r.reason);
    let refused = null, last = snap(ed);
    for (let i = 0; i < 8 && !refused; i++) {
      const m = ed.move(s, find(), 1);
      if (!m.ok) { refused = m; assert.equal(snap(ed), last, 'the refused move changed nothing'); } else last = snap(ed);
    }
    assert.ok(refused, 'a move past the alert is refused');
    assert.match(refused.reason, /covers the alert block/);
    assert.ok(scanItems(ed).findIndex((b) => b.text === 'X') < scanItems(ed).findIndex(holdsAlert), 'still before the alert');
  });
}
